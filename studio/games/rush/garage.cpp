// 800 Rush: the garage. Choose a race, paint the car, make it faster.
int screen = 0;  // 0 home, 1 choose a track, 2 paint and tune, 3 the three-day challenge
int mode = 0;    // 0 race, 1 championship, 2 time trial, 3 challenge, 4 watching a drive
int track = 0, level = 1, cash = 0, kind = 0, paint = 0, steer = 1;
float shown = 0, turnSpeed = 14, camSide = 0, fade = 1, shake = 0;
string leaving = "", saidName = "";
float asked = 0;  // seconds since the service was asked last
bool naming = false, invited = false;
Object car;
vector<string> paintNames = {"Cherry red", "Marina blue", "Malai white", "Marigold", "Parrot green", "Sky blue", "Kala black", "Teal", "Rani pink", "Jamun purple", "Copper", "Silver"};
vector<int> paintCost = {0, 0, 0, 0, 500, 0, 800, 800, 1200, 1200, 2000, 800};
vector<int> tuneCost = {500, 900, 1500, 2300, 3400};
vector<string> tuneNames = {"Engine", "Tyres", "Nitro"};
vector<string> steerNames = {"Calm", "Normal", "Sharp"};
vector<string> carTips = {"Light. Slides fill the boost sooner", "Faster, and holds the road better"};
vector<string> levels = {"Sunday drive", "Rush hour", "Full throttle"};

void moveInPaints() {  // before Sky blue and Silver came, the bought paints had other numbers
  if (load("paints") > 0.5) return;
  save("paints", 1);
  vector<int> old = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  for (int i = 5; i < 10; i++) old[i] = int(load("paint" + to_string(i)));
  save("paint5", 0);
  for (int i = 5; i < 10; i++) save("paint" + to_string(i + 1), old[i]);
  if (load("paint") >= 5) save("paint", load("paint") + 1);
}

void showCar() {
  paint = paintOf(kind);
  car.setSize(carLength(kind));
  car.setShape(carShape(kind));
  car.setColor(paints[paint]);
  vec3 p = car.position();
  car.setPosition(vec3(p.x, 0.08 + carRide(kind), p.z));
}

void takeCar(int to) {
  if (to == kind) return;
  kind = to;
  save("car", kind);
  showCar();
  playSound("whoosh", 0.7, 1.2);
  burst("sparkle", car.position() + vec3(0, 1, 0), 2);
}

void start() {
  car = find("Car");
  showTouchSettings(false);
  mode = int(load("mode", 0));
  track = int(load("track", 0));
  level = int(load("level", 1));
  cash = int(load("cash", 500));
  steer = clamp(int(load("steer", 1)), 0, 2);
  moveInPaints();
  kind = clamp(int(load("car", 0)), 0, 1);
  showCar();
  if (load("mute") < 0.5) playMusic("garage", 0.5);
  if (mode == 4) mode = 3;
  if (mode == 3 && load("back") > 0.5) { go(3); online("challenge"); }  // back from a race, not a fresh start
  save("back", 0);
  if (mode == 1 && load("stage") >= 3) { save("stage", 0); save("mode", 0); mode = 0; }
}

void go(int to) {
  screen = to;
  pick = 0;
  shown = 0;
  hover = -1;
}

void leave() {
  save("mode", mode);
  save("track", track);
  save("level", level);
  if (mode == 1) {
    save("stage", 0);
    for (int i = 0; i < 8; i++) save("cup" + to_string(i), 0);
    leaving = trackId(0);
  } else leaving = trackId(track);
  playSound("nitro", 0.7);
}

void home() {
  float x = 70, in = min(1.0, shown * 3), y = 268;
  float s = 1 - pow(1 - in, 3);
  title("800", x - 200 * (1 - s), 150, 150, CREAM);
  title("RUSH", x + 10 - 320 * (1 - s), 232, 92, GOLD);
  drawStyle(0.2);
  drawBox(x + 262, 66, 8, 166 * s, PINK, 3);
  drawStyle();
  vector<string> names = {"Race", "3-day challenge", "Championship", "Time trial", "Garage"};
  vector<string> tips = {"Seven rivals, two little legends", "A new road each day. Race everyone, climb the ranks", "Three tracks, one cup", "You against the clock and your own ghost", "Choose your car, paint it, make it faster"};
  for (int i = 0; i < 5; i++) {
    float slide = max(0.0, 1 - shown * 3 + i * 0.25);
    if (button(i, names[i], x - 420 * slide * slide, y + 10 + i * 68, 360, 58, 32)) {
      if (i == 1) { mode = 3; go(3); asked = 0; online("challenge"); return; }
      if (i < 4) { mode = i == 0 ? 0 : i - 1; go(1); pick = track; return; }
      go(2);
      return;
    }
  }
  words(tips[clamp(pick, 0, 4)], x + 8, y + 10 + 5 * 68 + 28, 21, CREAM);
  // the car, with arrows to change it
  float mid = max(W * 0.70, 640.0), cw = min(400.0, (W - mid) * 2 - 40);
  panel(mid - cw / 2, 588, cw, 92);
  title(carName(kind), mid, 630, 32, GOLD, "center");
  words(carTips[kind], mid, 660, 18, CREAM, "center");
  title("<", mid - cw / 2 + 30, 646, 40, CREAM, "center");
  title(">", mid + cw / 2 - 30, 646, 40, CREAM, "center");
  if (navX != 0 || tapped(mid - cw / 2, 588, cw, 92)) takeCar(1 - kind);
  bool mute = load("mute") > 0.5;
  string m = mute ? "Music off" : "Music on";
  float bw = textWidth(m, 20) + 40;
  panel(W - bw - 36, 30, bw, 42);
  words(m, W - 56, 58, 20, CREAM, "right");
  if (usingTouch()) {
    panel(W - bw - 256, 26, 200, 50);
    words("Touch controls", W - bw - 156, 58, 20, CREAM, "center");
    if (tapped(W - bw - 256, 16, 200, 70)) { playSound("click", 0.6); openTouchSettings(); }
  }
  if (tapped(W - bw - 36, 30, bw, 42) || keyPressed("m")) { save("mute", mute ? 0 : 1); if (mute) playMusic("garage", 0.5); else stopMusic(); }
}

void chooseTrack() {
  vector<string> heads = {"Choose a road", "Championship", "Time trial"};
  title(heads[mode], 66, 92, 54, CREAM);
  float gap = 22, w = min(360.0, (W - 132 - gap * 2) / 3), x0 = 66, y = 126, h = 344;
  if (mode != 1) pick = clamp(pick + navX, 0, 2);
  for (int i = 0; i < 3; i++) {
    float x = x0 + i * (w + gap), slide = max(0.0, 1 - shown * 3 + i * 0.25);
    bool on = mode == 1 || track == i;
    if (mode != 1 && navX != 0) track = pick;
    float yy = y + slide * slide * 90;
    drawOpacity(1 - min(1.0, slide));
    drawStyle(0, on ? 0.6 : 0.3);
    if (on) drawBox(x - 4, yy - 4, w + 8, h + 8, mode == 1 ? TEAL : GOLD, 18);
    drawStyle();
    drawFade(x, yy, w, h, trackSky(i), trackLand(i), true, 14);
    vector<vec3> line = trackLine(i);
    float size = min(w - 60, 180.0), cx = x + w / 2 - size / 2, cy = yy + 22;
    for (int pass = 0; pass < 2; pass++)
      for (int k = 0; k < line.size(); k++) {
        vec3 a = line[k], b = line[(k + 1) % line.size()];
        drawLine(cx + a.x * size, cy + a.y * size, cx + b.x * size, cy + b.y * size, pass == 0 ? 11 : 5, pass == 0 ? "#120b1cc0" : CREAM);
      }
    drawFade(x, yy + h - 136, w, 136, "#120b1c00", "#120b1ce6", true, 14);
    title(trackName(i), x + 18, yy + h - 74, 30, CREAM);
    float best = load("lap_" + trackId(i));
    words(best > 0 ? "Best lap " + clockText(best) : "Not driven yet", x + 18, yy + h - 44, 19, GOLD);
    words(trackBlurb(i), x + 18, yy + h - 18, w < 330 ? 14 : 16, CREAM);
    drawOpacity(1);
    if (mode != 1 && tapped(x, yy, w, h)) { if (track == i) { leave(); return; } track = i; playSound("click", 0.6); }
  }
  // how good the others are
  float dy = 506;
  if (mode != 2) {
    if (navY != 0) { level = clamp(level + navY, 0, 2); playSound("click", 0.5, 1.2); }
    words("Rivals", 70, dy + 32, 22, CREAM);
    for (int i = 0; i < 3; i++) {
      float x = 160 + i * 196;
      drawStyle(0.2);
      drawBox(x, dy, 184, 46, level == i ? TEAL : "#120b1cd0", 6);
      drawStyle();
      words(levels[i], x + 96, dy + 31, 21, level == i ? INK : CREAM, "center", 0.5);
      if (tapped(x, dy, 184, 46)) { level = i; playSound("click", 0.6, 1.2); }
    }
  } else words("Beat your best lap and race your own ghost", 70, dy + 32, 22, CREAM);
  bool go1 = okKey;
  okKey = false;
  int keep = pick;
  pick = 100;
  if (button(100, mode == 1 ? "Start the cup" : "Start", W - 366, 600, 300, 74, 38) || go1) { leave(); return; }
  if (button(101, "Back", 66, 608, 170, 58, 28) || backKey) { go(0); return; }
  pick = keep;
}

void tune() {
  float x = 66;
  title("Garage", x, 92, 54, CREAM);
  title(money(cash), W - 60, 84, 40, GOLD, "right");
  // what can be picked: 2 cars, 12 paints in two rows, 3 tunings, the steering
  int count = paints.size(), firstTune = 2 + count, total = firstTune + 4;
  if (pick < 2) {
    if (navX != 0) pick = clamp(pick + navX, 0, 1);
    if (navY > 0) pick = 2 + pick * 3;
  } else if (pick < firstTune) {
    int i = pick - 2;
    if (navX != 0) pick = 2 + clamp(i + navX, 0, count - 1);
    else if (navY > 0) pick = i < 6 ? pick + 6 : firstTune;
    else if (navY < 0) pick = i >= 6 ? pick - 6 : i < 3 ? 0 : 1;
  } else if (pick < total) {
    if (navY > 0) pick = min(pick + 1, total - 1);
    else if (navY < 0) pick = pick == firstTune ? 8 : pick - 1;
  }
  bool press = okKey;
  okKey = false;
  for (int i = 0; i < 2; i++) {
    float px = x + i * 212;
    if (tapped(px, 112, 204, 50)) { pick = i; press = true; }
    drawStyle(0.2);
    if (pick == i) drawBox(px - 3, 109, 210, 56, CREAM, 8);
    drawBox(px, 112, 204, 50, kind == i ? TEAL : "#120b1cf0", 6);
    drawStyle();
    words(carName(i), px + 102, 145, 23, kind == i ? INK : CREAM, "center", 0.6);
    if (pick == i && press) { press = false; takeCar(i); }
  }
  words("Paint", x + 4, 194, 22, CREAM);
  for (int i = 0; i < count; i++) {
    float px = x + 32 + (i % 6) * 70, py = 234 + (i / 6) * 70;
    bool have = paintCost[i] == 0 || load("paint" + to_string(i)) > 0.5;
    if (tapped(px - 34, py - 34, 68, 68)) { pick = 2 + i; press = true; }
    bool on = pick == 2 + i;
    if (on) drawRing(px, py, 32, 4, CREAM);
    drawStyle(0, 0.5);
    drawBox(px - 25, py - 25, 50, 50, paints[i], 25);
    drawStyle();
    if (paint == i) drawRing(px, py, 13, 6, i == 2 || i == 11 ? INK : CREAM);
    if (!have) { drawBox(px - 28, py + 10, 56, 21, "#120b1ce0", 8); words(to_string(paintCost[i]), px, py + 26, 15, GOLD, "center"); }
    if (on && press) {
      press = false;
      if (!have && cash >= paintCost[i]) { cash -= paintCost[i]; save("cash", cash); save("paint" + to_string(i), 1); have = true; playSound("coin"); }
      if (have) { paint = i; save(paintKey(kind), i); playSound("whoosh", 0.7, 1.4); burst("sparkle", car.position() + vec3(0, 1, 0), 2); }
      else { shake = 0.4; playSound("hurt", 0.4); }
    }
  }
  bool overPaint = pick >= 2 && pick < firstTune;
  car.setColor(paints[overPaint ? pick - 2 : paint]);
  if (overPaint) words(paintNames[pick - 2], x + 84, 194, 22, GOLD);
  for (int i = 0; i < 3; i++) {
    float y = 348 + i * 62;
    int have = int(load("tune" + to_string(i))), id = firstTune + i;
    if (tapped(x, y, 416, 54)) { pick = id; press = true; }
    bool on = pick == id;
    panel(x, y, 416, 54, on ? "#3a1a4ae6" : "#120b1cc8");
    title(tuneNames[i], x + 22, y + 36, 26, CREAM);
    for (int k = 0; k < 5; k++) { drawStyle(0.2); drawBox(x + 142 + k * 28, y + 16, 22, 22, k < have ? GOLD : "#ffffff30", 3); drawStyle(); }
    if (have < 5) words(money(tuneCost[have]), x + 400, y + 35, 20, cash >= tuneCost[have] ? TEAL : "#a89bb0", "right"); else words("Full", x + 400, y + 35, 20, TEAL, "right");
    if (on && press) {
      press = false;
      if (have < 5 && cash >= tuneCost[have]) { cash -= tuneCost[have]; save("cash", cash); save("tune" + to_string(i), have + 1); playSound("powerup"); burst("sparks", car.position() + vec3(0, 0.6, 0), 2); }
      else { shake = 0.4; playSound("hurt", 0.4); }
    }
  }
  // how the car answers the wheel
  float sy = 534;
  bool onSteer = pick == total - 1;
  panel(x, sy, 416, 54, onSteer ? "#3a1a4ae6" : "#120b1cc8");
  title("Steering", x + 22, sy + 36, 26, CREAM);
  int to = onSteer && navX != 0 ? clamp(steer + navX, 0, 2) : onSteer && press ? (steer + 1) % 3 : steer;
  for (int i = 0; i < 3; i++) {
    float px = x + 142 + i * 90;
    if (tapped(px, sy, 86, 54)) { pick = total - 1; to = i; }
    drawStyle(0.2);
    drawBox(px, sy + 9, 86, 36, steer == i ? TEAL : "#ffffff20", 5);
    drawStyle();
    words(steerNames[i], px + 43, sy + 34, 18, steer == i ? INK : CREAM, "center", 0.5);
  }
  if (to != steer) { steer = to; save("steer", steer); playSound("click", 0.6, 1.2); }
  if (shake > 0) title("Win races to earn more", W - 60, 124, 22, PINK, "right");
  int keep = pick;
  pick = 200;
  if (button(200, "Done", x, 608, 170, 58, 28) || backKey) { go(0); return; }
  pick = keep;
}

// ---------------------------------------------------------------- the three-day challenge
void onMessage(string what) {
  if (what != "online") return;
  if (onlineText("answer") == "challenge" || onlineText("answer") == "name") asked = 0;
}
void askName() { naming = true; askText("Your racing name. Everyone sees it", onlineText("name"), 16); }

void challenge(float dt) {
  string state = onlineText("state");
  bool ok = state == "ok", off = state == "offline";
  asked += dt;
  if (ok && asked > 45) { asked = 0; online("challenge"); }
  float left = onlineNumber("left") - asked;
  if (ok && left < 0 && asked > 3) { asked = 0; online("challenge"); }
  title("3-day challenge", 66, 84, 50, CREAM);
  if (ok) words("Challenge " + to_string(int(onlineNumber("number"))) + ", day " + to_string(int(onlineNumber("day"))) + " of 3.  Ends in " + longTime(left), 70, 116, 21, GOLD, "left", 0.5);
  // a name first
  if (state == "name" && !naming && !invited && shown > 0.3) { invited = true; askName(); }
  if (naming) {
    if (isTyping()) {
      okKey = false;
      if (!drawTyping()) return;  // the page around the game shows a text field
      panel(W / 2 - 260, 250, 520, 130, "#120b1cf0");
      words("Your racing name. Everyone sees it", W / 2 - 230, 296, 21, CREAM);
      title(typedText() + (mod(time(), 0.9) < 0.5 ? "_" : ""), W / 2 - 230, 350, 38, TEAL);
      return;
    }
    naming = false;
    saidName = typedText();
    shown = 0;
    if (saidName.size() > 0 && saidName != onlineText("name")) { onlineAddText("name", saidName); online("name"); }
    else if (state == "name") { go(0); return; }
    okKey = false;
  }
  string problem = onlineText("problem");
  if (state == "") {
    if (shown > 0.4) title("Looking who is here" + string(mod(time(), 1.2) < 0.4 ? "." : mod(time(), 1.2) < 0.8 ? ".." : "..."), W / 2, 340, 34, CREAM, "center");
  } else if (state == "name" && problem == "") {
    if (shown > 0.6) title("One moment", W / 2, 340, 34, CREAM, "center");
  } else if (!ok) {
    panel(66, 190, W - 132, 190);
    title(state == "blocked" ? "You can't take part" : state == "name" ? "Choose another name" : "No connection", 100, 250, 38, CREAM);
    words(problem != "" ? problem : state == "blocked" ? "The organiser has stopped this player" : "The challenge needs the internet", 100, 292, 22, CREAM);
    if (off) words("You can still practise in Time trial", 100, 332, 20, TEAL);
  } else {
    // the three roads
    float w = min(560.0, W * 0.46), x = 66;
    int day = int(onlineNumber("day"));
    if (navY != 0) { track = clamp(track + navY, 0, 2); playSound("click", 0.4, 1.3); }
    for (int i = 0; i < 3; i++) {
      string at = "levels." + to_string(i) + ".";
      bool open = i < day, on = track == i;
      float y = 140 + i * 146, slide = max(0.0, 1 - shown * 3 + i * 0.25), xx = x - slide * slide * 300;
      drawStyle(0, on ? 0.6 : 0.3);
      if (on) drawBox(xx - 4, y - 4, w + 8, 140, open ? GOLD : "#8c7f98", 16);
      drawStyle();
      drawFade(xx, y, w, 132, open ? trackSky(i) : "#3a3346", open ? trackLand(i) : "#211a2c", false, 12);
      drawFade(xx, y, w, 132, "#120b1cd8", "#120b1c50", false, 12);
      vector<vec3> line = trackLine(i);
      float size = 100, cx = xx + w - size - 18, cy = y + 16;
      for (int k = 0; k < line.size(); k++) { vec3 a = line[k], b = line[(k + 1) % line.size()]; drawLine(cx + a.x * size, cy + a.y * size, cx + b.x * size, cy + b.y * size, 4, open ? CREAM : "#8c7f98"); }
      words("Day " + to_string(i + 1), xx + 18, y + 28, 18, open ? GOLD : "#a89bb0", "left", 0.5);
      title(trackName(i), xx + 18, y + 62, 30, open ? CREAM : "#b9adc4");
      float score = onlineNumber(at + "score");
      int tries = int(onlineNumber(at + "tries")), most = int(onlineNumber("limit"));
      if (!open) words("Opens in " + longTime(onlineNumber(at + "opens") - asked), xx + 18, y + 94, 19, CREAM);
      else {
        words(score > 0 ? points(int(score)) + " points,  " + clockText(onlineNumber(at + "time")) : "Not raced yet", xx + 18, y + 92, 20, CREAM, "left", 0.5);
        string t = most > 0 ? to_string(max(0, most - tries)) + " of " + to_string(most) + " tries left" : tries == 1 ? "1 try" : tries > 0 ? to_string(tries) + " tries" : "";
        if (onlineNumber(at + "top") > 0) t = t + (t != "" ? ",  " : "") + "best of all " + points(int(onlineNumber(at + "top")));
        words(t, xx + 18, y + 118, 16, "#e6d8ea");
      }
      if (tapped(xx, y, w, 132)) { track = i; playSound("click", 0.6); }
    }
    // the ranks
    float bx = x + w + 34, bw = W - bx - 66;
    int rows = onlineCount("rows");
    words(rows > 0 ? "Ranks,  " + to_string(int(onlineNumber("players"))) + (onlineNumber("players") == 1 ? " driver" : " drivers") : "Ranks", bx, 160, 22, CREAM, "left", 0.5);
    if (rows == 0) {
      panel(bx, 176, bw, 96);
      words("Nobody has a score yet.", bx + 22, 216, 21, CREAM);
      words("Be the first!", bx + 22, 246, 21, GOLD);
    }
    for (int i = 0; i < rows; i++) {
      string at = "rows." + to_string(i) + ".";
      bool me = onlineNumber(at + "me") > 0;
      float y = 176 + i * 48, slide = max(0.0, 1 - shown * 4 + i * 0.2);
      if (y > 540) break;
      drawOpacity(1 - min(1.0, slide));
      panel(bx, y, bw, 43, me ? "#ff2e6ed8" : "#120b1cd0");
      int rank = int(onlineNumber(at + "rank"));
      title(to_string(rank), bx + 30, y + 31, 25, rank == 1 ? GOLD : CREAM, "center");
      string color = onlineText(at + "color");
      drawBox(bx + 56, y + 9, 12, 25, color != "" ? color : CREAM, 3);
      words(onlineText(at + "name"), bx + 80, y + 30, 21, CREAM, "left", 0.5);
      words(points(int(onlineNumber(at + "score"))), bx + bw - 16, y + 30, 21, CREAM, "right", 0.5);
      if (bw > 430) words(onlineText(at + "title"), bx + bw - 100, y + 29, 17, me ? CREAM : titleColor(onlineText(at + "title")), "right");
      drawOpacity(1);
    }
    if (onlineCount("last") > 0) words("Last challenge won by " + onlineText("last.0.name"), bx, 588, 18, GOLD);
    if (onlineNumber("local") > 0) words("Only on this device: this copy has no challenge server", bx, 564, 17, "#e6d8ea");
    words("Same engine and tyres for all. Time counts most, slides add points. The organiser can watch every drive", x, 588, 17, "#e6d8ea");
  }
  bool go1 = okKey;
  okKey = false;
  pick = 100;
  if (ok) {
    bool open = track < int(onlineNumber("day"));
    int most = int(onlineNumber("limit"));
    bool spent = most > 0 && onlineNumber("levels." + to_string(track) + ".tries") >= most;
    pick = open && !spent ? 100 : 0;
    if (button(100, !open ? "Not open yet" : spent ? "No tries left" : "Race", W - 366, 612, 300, 74, open && !spent ? 38 : 26) || go1) {
      if (open && !spent) { leave(); return; }
      playSound("hurt", 0.4);
    }
    if (button(102, "Change name", 256, 626, 220, 58, 24)) { askName(); return; }
  } else if (off && (button(100, "Try again", W - 366, 612, 300, 74, 34) || go1)) { shown = 0; online("challenge"); }
  if (state == "name" && problem != "" && (button(100, "Type a name", W - 366, 612, 300, 74, 34) || go1)) { askName(); return; }
  if (button(101, "Back", 66, 626, 170, 58, 28) || backKey) { mode = 0; go(0); }
}

void update(float dt) {
  readKeys();
  string watch = onlineText("watch.level");  // the admin wants to see a drive
  if (watch != "" && leaving == "") { save("mode", 4); leaving = watch; }
  shown += dt;
  shake = max(0.0, shake - dt);
  fade = max(0.0, fade - dt * 1.6);
  if (leaving == "") {
    drawFade(0, 0, screen == 1 || screen == 3 ? W : 640, 720, "#120b1ce0", screen == 1 || screen == 3 ? "#120b1c90" : "#120b1c00");
    if (screen == 0) { pick = clamp(pick, 0, 4); if (navY != 0) { pick = (pick + navY + 5) % 5; playSound("click", 0.25, 1.3); } home(); }
    else if (screen == 1) chooseTrack();
    else if (screen == 2) tune();
    else challenge(dt);
  }
  // the car turns slowly; the camera leaves room for the menu
  car.turn(turnSpeed * dt);
  float want = screen == 1 || screen == 3 ? 0.0 : 1.0;
  camSide = lerp(camSide, want, min(1.0, dt * 3));
  vec3 at = vec3(-1.55 * camSide, 0.75 - 0.35 * (1 - camSide), 0);
  cameraFrom(vec3(-1.3 * camSide + sin(time() * 0.12) * 0.25, 1.35 + (1 - camSide) * 1.1, 6.3 + (1 - camSide) * 1.6), at);
  if (leaving != "") {
    fade += dt * 4;
    if (fade > 1.15) loadScene(leaving);
  }
  if (fade > 0) { drawOpacity(min(1.0, fade)); drawBox(0, 0, W, 720, INK); drawOpacity(1); }
  if (W < 760) words("Turn your device sideways", W / 2, 700, 24, GOLD, "center");
}
