// ---- shared by the menu and the race: colours, keys and buttons
const string INK = "#120b1c";
const string CREAM = "#fff3dc";
const string GOLD = "#ffb21e";
const string PINK = "#ff2e6e";
const string TEAL = "#1fd1c1";

const vector<string> paints = {"#c3121a", "#1f5fd0", "#f4efe2", "#f2a900", "#2f9e4f", "#6fa8d6", "#15161b", "#10a7a0", "#ea2f86", "#5b2a9d", "#a8512a", "#aeb4ba"};
const vector<float> steers = {0.7, 1, 1.4};  // how quickly the car answers: calm, normal, sharp

/// Every car keeps its own paint.
string paintKey(int car) { return car == 0 ? "paint" : "paint_" + to_string(car); }
int paintOf(int car) { return clamp(int(load(paintKey(car), car == 1 ? 5 : 0)), 0, 11); }

float W = 1280;
int navX = 0, navY = 0;
bool okKey = false, backKey = false;
float lastX = 0, lastY = 0;
int pick = 0, hover = -1;

void readKeys() {
  W = screenWidth();
  float x = axisX(), y = axisY();
  navX = 0;
  navY = 0;
  if (x > 0.5 && lastX <= 0.5) navX = 1;
  if (x < -0.5 && lastX >= -0.5) navX = -1;
  if (y < -0.5 && lastY >= -0.5) navY = 1;
  if (y > 0.5 && lastY <= 0.5) navY = -1;
  lastX = x;
  lastY = y;
  okKey = keyPressed("enter") || keyPressed("space");
  backKey = keyPressed("escape") || keyPressed("backspace") || keyPressed("e");
}
string two(int n) { return (n < 10 ? "0" : "") + to_string(n); }
string clockText(float t) {
  if (t <= 0 || t > 3000) return "--:--.--";
  int c = int(t * 100 + 0.5);
  return to_string(c / 6000) + ":" + two(c / 100 % 60) + "." + two(c % 100);
}
/// "2 d 04:12:09", for how long something still takes.
string longTime(float left) {
  int s = int(max(0.0, left)), d = s / 86400;
  return (d > 0 ? to_string(d) + " d " : "") + two(s / 3600 % 24) + ":" + two(s / 60 % 60) + ":" + two(s % 60);
}
string points(int n) { return n >= 1000 ? to_string(n / 1000) + "," + two(n % 1000 / 10) + to_string(n % 10) : to_string(n); }
string titleColor(string t) { return t == "Champion" || t == "Gold" ? GOLD : t == "Podium" ? TEAL : t == "Silver" ? "#cfd6e6" : "#e0a070"; }
int carNumber(string name) { return name == "Maruti Alto" ? 1 : 0; }
string money(int n) {
  string s = to_string(n);
  if (n >= 100000) s = to_string(n / 100000) + "," + two(n / 1000 % 100) + "," + two(n % 1000 / 10) + to_string(n % 10);
  else if (n >= 1000) s = to_string(n / 1000) + "," + two(n % 1000 / 10) + to_string(n % 10);
  return "Rs " + s;
}
void title(string t, float x, float y, float size, string color, string align = "left") {
  drawStyle(0.2, 0.6, 0.85);
  drawText(t, x, y, size, color, align);
  drawStyle();
}
void words(string t, float x, float y, float size, string color, string align = "left", float bold = 0.35) {
  drawStyle(0, color == INK ? 0.0 : 0.35, bold);
  drawText(t, x, y, size, color, align);
  drawStyle();
}
void panel(float x, float y, float w, float h, string color = "#120b1cc8") {
  drawStyle(0.2);
  drawBox(x, y, w, h, color, 6);
  drawStyle();
}
/// A slanted button. Says true when it is chosen by a tap, a click or a key.
bool button(int index, string text, float x, float y, float w, float h, float size = 30) {
  bool over = pointerIn(x, y, w, h) && !usingTouch();
  if (over && hover != index) { hover = index; pick = index; playSound("click", 0.25, 1.3); }
  if (!over && hover == index) hover = -1;
  bool on = pick == index;
  drawStyle(0.2, on ? 0.5 : 0.0);
  if (on) drawFade(x, y, w, h, "#ff2e6e", "#ff9d1e", false, 6);
  else drawBox(x, y, w, h, "#120b1cd0", 6);
  drawStyle(0.2);
  drawBox(x, y, 7, h, on ? CREAM : PINK, 3);
  title(text, x + 28, y + h / 2 + size * 0.36, size, CREAM);
  if (tapped(x, y, w, h) || (on && okKey)) {
    pick = index;
    okKey = false;
    playSound("click", 0.8);
    return true;
  }
  return false;
}
