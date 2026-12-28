// 800 Rush: one race. Runs the grid, the countdown, laps, places, boosts, the results and the cup.
struct Racer {
  Object car;
  string name;
  string color;
  float dist = 0;    // metres since the start line; below 0 on the grid
  float last = 0;    // where it was along the road
  float finish = 0;  // race time, 0 = still driving
  float skill = 1;
  float laneTime = 0;
  float padTime = 0;
  int place = 1;
  int points = 0;
};
struct Note { string text; string color; float age = 0; };

vector<Racer> racers;
vector<int> order;       // racers from first to last
vector<Note> notes;
vector<Object> cups;
vector<float> cupBack;
vector<vec3> cupAt;
vector<Object> pads;
vector<Object> loose;
vector<float> trail;     // this lap for the ghost
vector<float> best;      // the best lap
Object ghost;

int phase = 0;           // 0 fly-over, 1 countdown, 2 race, 3 results
int mode = 0, track = 0, level = 1, laps = 3, me = 7;
float road = 1000, startAt = 0, t = 0, raceTime = 0, lapTime = 0, sinceLine = 0, bestLap = 0, record = 0, raceBest = 0;
int lap = 1, style = 0, lastBeep = 9, resultPage = 0, reward = 0, cash = 0;
float power = 0.4, wrong = 0, driftTime = 0, airBest = 0, flash = 0, shown = 0, fade = 1, orbit = 0, draftTime = 0, rocket = 0;
bool paused = false, bonnet = false, newRecord = false;
string leaving = "";
vector<int> prize = {1500, 1100, 850, 650, 500, 400, 300, 200};
vector<int> cupPoints = {10, 8, 6, 5, 4, 3, 2, 1};
vector<string> suffix = {"st", "nd", "rd", "th", "th", "th", "th", "th"};
vector<string> songs = {"bhangra", "desert", "neon"};

void note(string text, string color) {
  for (int i = 0; i < notes.size(); i++) if (notes[i].text == text && notes[i].age < 1.4) { notes[i].age = 0.15; return; }
  Note n;
  n.text = text;
  n.color = color;
  notes.push_back(n);
  if (notes.size() > 4) notes.removeAt(0);
}
float around(float d) {  // the short way round the lap
  if (d > road / 2) d -= road;
  if (d < -road / 2) d += road;
  return d;
}
void music() { if (load("mute") < 0.5) playMusic(songs[track], 0.42); else stopMusic(); }

void start_race() {
  string id = self.tag();
  track = id == "fort" ? 1 : id == "neon" ? 2 : 0;
  mode = int(load("mode", 0));
  level = int(load("level", 1));
  cash = int(load("cash", 500));
  road = roadLength();
  startAt = roadStart();
  record = load("lap_" + id);
  bestLap = record;
  vector<string> names = {"Bunty", "Guddu", "Pinky", "Rocky", "Chintu", "Sweety", "Lucky"};
  int kind = int(load("car", 0)), paint = paintOf(kind), motor = int(load("tune0")), tyres = int(load("tune1")), tank = int(load("tune2"));
  power = 0.4 + tank * 0.1;
  for (int i = 0; i < 8; i++) {
    Racer r;
    r.car = i == me ? find("Player") : find("Rival " + to_string(i + 1));
    if (i < me && mode == 2) { r.car.destroy(); continue; }
    if (i == me) {
      r.name = "You";
      r.color = paints[paint];
      r.car.setSize(carLength(kind));
      r.car.setShape(carShape(kind));
      // the 800 is light and loves to slide, the Alto is faster and holds the road better
      if (kind == 0) { r.car.setCar(158 + motor * 4, 11.8 + motor * 0.6, 1.6 + tyres * 0.07); r.car.setCarStyle("drift", 1.2); }
      else r.car.setCar(163 + motor * 4, 11 + motor * 0.6, 1.66 + tyres * 0.07);
      r.car.setCarStyle("steering", steers[clamp(int(load("steer", 1)), 0, 2)]);
      r.car.setNitro(power);
    } else {
      r.name = names[i];
      int c = (i * 5 + 1 + track) % 12;
      if (c == paint) c = (36 + track) % 12;
      r.color = paints[c];
      r.skill = 0.66 + level * 0.15 + (3 - i) * 0.015;
      r.car.setCar(148 + level * 9, 10.6 + level * 0.9, 1.6);
      r.car.setLane(random(-0.7, 0.7));
      r.points = int(load("cup" + to_string(i)));
    }
    r.car.setColor(r.color);
    r.car.holdCar(true);
    r.last = r.car.roadDistance();
    r.dist = around(r.last - startAt);
    racers.push_back(r);
  }
  if (mode == 2) {
    me = 0;
    racers[0].car.putOnRoad(startAt - 6);
    racers[0].last = racers[0].car.roadDistance();
    racers[0].dist = around(racers[0].last - startAt);
  } else racers[me].points = int(load("cup" + to_string(me)));
  ghost = find("Ghost");
  int driven = int(load("ghost_" + id + "_car"));
  ghost.setSize(carLength(driven));
  ghost.setShape(carShape(driven));
  ghost.hide();
  int n = int(load("ghost_" + id + "_n"));
  if (mode == 2) for (int i = 0; i < n; i++) best.push_back(load("ghost_" + id + "_" + to_string(i)));
  for (int i = 0; i < countTag("chai"); i++) { cups.push_back(tagged("chai", i)); cupBack.push_back(0); cupAt.push_back(tagged("chai", i).position()); }
  for (int i = 0; i < countTag("pad"); i++) pads.push_back(tagged("pad", i));
  for (int i = 0; i < countTag("loose"); i++) loose.push_back(tagged("loose", i));
  bonnet = load("bonnet") > 0.5;
  music();
}

// ---------------------------------------------------------------- the race itself
void places() {
  order.clear();
  for (int i = 0; i < racers.size(); i++) {
    int at = 0;
    while (at < order.size()) {
      int o = order[at];
      bool before = false;
      if (racers[i].finish > 0) before = racers[o].finish <= 0 || racers[i].finish < racers[o].finish;
      else if (racers[o].finish <= 0) before = racers[i].dist > racers[o].dist;
      if (before) break;
      at++;
    }
    order.insertAt(at, i);
  }
  for (int i = 0; i < order.size(); i++) racers[order[i]].place = i + 1;
}

void keepGhost() {
  string id = "ghost_" + trackId(track) + "_";
  int kind = int(load("car", 0));
  save(id + "car", kind);
  ghost.setSize(carLength(kind));
  ghost.setShape(carShape(kind));
  best.clear();
  for (int i = 0; i < trail.size(); i++) best.push_back(trail[i]);
  for (int i = 0; i < best.size(); i++) { save(id + to_string(i), best[i]); if (i % 40 == 39) nextFrame(); }
  save(id + "n", best.size());
}

void lapDone() {
  float took = lapTime;
    if (raceBest <= 0 || took < raceBest) raceBest = took;
    if (record <= 0 || took < record) {
      record = took;
      newRecord = true;
      save("lap_" + trackId(track), took);
      note("New best lap  " + clockText(took), GOLD);
      if (mode == 2) broadcast("ghost");
    } else note("Lap " + to_string(lap) + "  " + clockText(took), CREAM);
  lapTime = 0;
  if (lap < laps) {
    lap++;
    playSound("bell", 0.5);
    if (lap == laps) note("Last lap!", PINK);
  }
}
void onMessage(string what) { if (what == "ghost") { keepGhost(); } }

void progress(float dt) {
  for (int i = 0; i < racers.size(); i++) {
    float s = racers[i].car.roadDistance();
    float was = racers[i].dist;
    racers[i].dist += around(s - racers[i].last);
    racers[i].last = s;
    if (phase != 2) continue;
    if (racers[i].finish <= 0 && racers[i].dist >= laps * road) {
      racers[i].finish = raceTime;
      if (i == me) { lapDone(); finish(); }
      else racers[i].car.setCarLimit(0.8);
    } else if (i == me && was < 0 && racers[i].dist >= 0) { trail.clear(); sinceLine = 0; }
    else if (i == me && racers[i].dist >= lap * road) { lapDone(); trail.clear(); sinceLine = 0; }
  }
}

void rivals(float dt) {
  float mine = racers[me].dist;
  for (int i = 0; i < racers.size(); i++) {
    if (i == me || racers[i].finish > 0) continue;
    // everyone stays within reach: faster when behind you, slower when far ahead
    float gap = mine - racers[i].dist;
    racers[i].car.setCarLimit(1 + clamp(gap / 420, level == 2 ? -0.05 : -0.09, 0.05 + level * 0.02));
    racers[i].laneTime -= dt;
    if (racers[i].laneTime <= 0) { racers[i].laneTime = random(4, 11); racers[i].car.setLane(random(-0.8, 0.8)); }
  }
}

void things(float dt) {
  Object car = racers[me].car;
  vec3 at = car.position();
  for (int i = 0; i < cups.size(); i++) {
    if (cupBack[i] > 0) {
      cupBack[i] -= dt;
      if (cupBack[i] <= 0) cups[i].show();
      continue;
    }
    if (distance(cupAt[i], cameraPosition()) < 160) {
      cups[i].turn(120 * dt);
      cups[i].setPosition(cupAt[i] + vec3(0, 0.12 * sin(time() * 3 + i), 0));
    }
    for (int k = 0; k < racers.size(); k++) {
      if (distance(racers[k].car.position(), cupAt[i]) > 2.1) continue;
      cupBack[i] = 7;
      cups[i].hide();
      racers[k].car.setNitro(racers[k].car.nitro() + 0.25 + (k == me ? (power - 0.4) * 0.2 : 0.0));
      if (k == me) { playSound("coin", 0.7); burst("sparkle", cupAt[i], 1.5); note("Chai!  Nitro up", GOLD); flash = 0.25; }
      break;
    }
  }
  for (int k = 0; k < racers.size(); k++) {
    racers[k].padTime = max(0.0, racers[k].padTime - dt);
    if (racers[k].padTime > 0) continue;
    for (int i = 0; i < pads.size(); i++) {
      vec3 d = racers[k].car.position() - pads[i].position();
      if (abs(d.x) + abs(d.z) > 4 || abs(d.y) > 2 || length(d) > 2.7) continue;
      racers[k].padTime = 1.2;
      racers[k].car.boost(0.36, 1.15);
      if (k == me) { flash = 0.4; note("Boost!", TEAL); }
    }
  }
  if (car.carSpeed() > 45)
    for (int i = 0; i < loose.size(); i++) {
      if (distance(loose[i].position(), at) > 2.6) continue;
      playSound(loose[i].name() == "Trafficcone" ? "pop" : "smash", 0.7, random(0.85, 1.15));
      burst("puff", loose[i].position(), 1);
      cameraShake(0.12, 0.25);
      style += 25;
      car.setNitro(car.nitro() + 0.04);
      note("Smash  +25", CREAM);
      loose.removeAt(i);
      break;
    }
}

void tricks(float dt) {
  Object car = racers[me].car;
  if (car.isDrifting()) driftTime += dt;
  else {
    if (driftTime > 1.1) {
      int points = int(driftTime * 40);
      style += points;
      note((driftTime > 3 ? "Super drift  +" : "Drift  +") + to_string(points), driftTime > 3 ? PINK : TEAL);
    }
    driftTime = 0;
  }
  float air = car.airTime();
  if (air > 0) airBest = max(airBest, air);
  else {
    if (airBest > 0.55) { int points = int(airBest * 120); style += points; note("Big air  +" + to_string(points), GOLD); }
    airBest = 0;
  }
  if (t > 8 && car.slipstream() > 0.6) draftTime += dt; else draftTime = 0;
  if (draftTime > 1.2) { draftTime = -4; style += 40; note("Slipstream  +40", TEAL); }
  vec3 way = roadDirection(racers[me].last);
  bool back = dot(car.velocity(), way) < -4;
  wrong = back ? wrong + dt : 0;
}

void ghosts(float dt) {
  if (mode != 2) return;
  if (racers[me].dist < 0) return;
  sinceLine += dt;
  if (trail.size() < 600 && sinceLine >= trail.size() * 0.2) {
    float side = clamp(racers[me].car.roadSide(), -15.0, 15.0), along = racers[me].dist - (lap - 1) * road;
    trail.push_back(floor(max(0.0, along) * 10) * 64 + floor((side + 16) * 2));
  }
  int k = int(sinceLine / 0.2);
  if (best.size() < 5 || k + 1 >= best.size()) { ghost.hide(); return; }
  float f = sinceLine / 0.2 - k, a = best[k], b = best[k + 1];
  float s = lerp(floor(a / 64), floor(b / 64), f) / 10, side = lerp(mod(a, 64), mod(b, 64), f) / 2 - 16;
  vec3 p = roadPoint(startAt + s, side), q = roadPoint(startAt + s + 3, lerp(side, mod(b, 64) / 2 - 16, 0.5));
  ghost.setPosition(p + vec3(0, 0.72, 0));
  ghost.lookAt(q + vec3(0, 0.72, 0));
  float near = distance(p, racers[me].car.position());
  ghost.setOpacity(clamp(near / 14, 0.12, 0.42));
  ghost.show();
}

void finish() {
  phase = 3;
  t = 0;
  shown = 0;
  resultPage = 0;
  pick = 0;
  ghost.hide();
  places();
  Object car = racers[me].car;
  car.autoDrive(0.8);
  car.setCarLimit(0.62);
  burst("confetti", car.position() + car.forward() * 14.0 + vec3(0, 5, 0), 3);
  int p = racers[me].place;
  playSound(p <= 3 ? "win" : "lose", 0.8);
  if (p <= 3) playSound("cheer", 0.5);
  stopMusic();
  if (mode == 2) reward = newRecord ? 600 : 200;
  else reward = int(prize[p - 1] * (0.8 + level * 0.25));
  reward += style;
  save("cash", cash + reward);
  // the others get the time they would have needed
  for (int i = 0; i < racers.size(); i++) if (racers[i].finish <= 0) racers[i].finish = raceTime + max(0.2, laps * road - racers[i].dist) / (36 + level * 3);
  places();
  if (mode == 1) {
    for (int i = 0; i < racers.size(); i++) { racers[i].points += cupPoints[racers[i].place - 1]; save("cup" + to_string(i), racers[i].points); }
    save("stage", load("stage") + 1);
  }
}

// ---------------------------------------------------------------- what is on the screen
void dial() {
  Object car = racers[me].car;
  float speed = car.carSpeed(), n = car.nitro();
  bool touch = usingTouch();
  float x = touch ? W / 2 : W - 128, y = touch ? 648 : 586, r = touch ? 58 : 92;
  if (touch) { drawStyle(0, 0, 0); drawBox(x - 70, y - 66, 140, 132, "#120b1c70", 66); }
  else { drawBox(x - r - 14, y - r - 14, (r + 14) * 2, (r + 14) * 2, "#120b1c90", r + 14); }
  drawRing(x, y, r, 10, "#ffffff2c", -130, 130);
  float f = clamp(car.engineSpeed() / 6400, 0.0, 1.0);
  if (f > 0.01) drawRing(x, y, r, 10, f > 0.88 ? PINK : CREAM, -130, -130 + 260 * f);
  drawRing(x, y, r - 15, 9, "#ffffff20", -130, 130);
  if (n > 0.01) drawRing(x, y, r - 15, 9, car.isBoosting() ? "#7df3ff" : TEAL, -130, -130 + 260 * n);
  drawStyle(0.12, 0.6, 0.8);
  drawText(to_string(int(speed)), x + 2, y + (touch ? 12 : 18), touch ? 40 : 62, car.isBoosting() ? GOLD : CREAM, "center");
  words("km/h", x, y + (touch ? 32 : 44), touch ? 14 : 18, "#d9cbe0", "center");
  int g = car.gear();
  if (!touch) words("Gear " + to_string(max(1, g)), x, y + 78, 18, GOLD, "center", 0.6);
}

void driftMeter() {
  Object car = racers[me].car;
  if (!car.isDrifting()) return;
  int l = car.driftLevel();
  vector<string> colors = {CREAM, "#4aa8ff", "#ff9a2e", "#c45bff"};
  float w = 220, x = W / 2 - w / 2, y = 520, f = min(1.0, car.driftCharge() / 2.6);
  drawStyle(0.2);
  drawBox(x, y, w, 12, "#120b1ca0", 4);
  if (f > 0.02) drawBox(x, y, w * f, 12, colors[l], 4);
  drawStyle();
  if (l > 0) title(l == 3 ? "Let go!" : l == 2 ? "Better!" : "Good", W / 2, y - 10, 26, colors[l], "center");
}

void map() {
  float s = 150, x = W - s - 34, y = 78;
  drawRoad(x, y, s, s, 9, "#120b1cb0");
  drawRoad(x, y, s, s, 4, "#ffffffd0");
  vec3 line = onRoadMap(roadPoint(startAt));
  drawBox(line.x - 3, line.y - 7, 6, 14, PINK, 2);
  for (int k = order.size() - 1; k >= 0; k--) {
    int i = order[k];
    vec3 p = onRoadMap(racers[i].car.position());
    float r = i == me ? 9 : 6;
    drawBox(p.x - r - 2, p.y - r - 2, r * 2 + 4, r * 2 + 4, i == me ? CREAM : INK, r + 2);
    drawBox(p.x - r, p.y - r, r * 2, r * 2, racers[i].color, r);
  }
  if (mode == 2 && ghost.isVisible()) { vec3 p = onRoadMap(ghost.position()); drawRing(p.x, p.y, 7, 3, CREAM); }
}

void board() {
  float x = 38;
  if (mode != 2) {
    int p = racers[me].place;
    drawStyle(0.2, 0.7, 0.9);
    drawText(to_string(p), x, 118, 116, p == 1 ? GOLD : CREAM);
    float w = textWidth(to_string(p), 116);
    drawStyle(0.2, 0.7, 0.8);
    drawText(suffix[p - 1], x + w + 18, 74, 38, p == 1 ? GOLD : CREAM);
    drawText("/ " + to_string(racers.size()), x + w + 10, 118, 30, "#d9cbe0");
    drawStyle();
    // who is around you
    for (int k = 0; k < order.size(); k++) {
      int i = order[k];
      if (abs(k + 1 - p) > 2 && k > 0) continue;
      float y = 146 + k * 30;
      drawStyle(0.2);
      drawBox(x - 6, y, 168, 26, i == me ? "#ff2e6ed0" : "#120b1c90", 4);
      drawBox(x + 24, y + 5, 9, 16, racers[i].color, 2);
      drawStyle();
      words(to_string(k + 1), x + 12, y + 20, 18, CREAM, "center");
      words(racers[i].name, x + 42, y + 20, 18, CREAM);
    }
  }
  drawStyle(0.2, 0.6, 0.8);
  drawText("Lap " + to_string(lap) + "/" + to_string(laps), W / 2, 54, 40, CREAM, "center");
  drawStyle();
  words(clockText(max(0.01, lapTime)), W / 2, 84, 24, GOLD, "center", 0.5);
  if (record > 0) words("Best " + clockText(record), W / 2, 108, 17, "#e6d8ea", "center");
}

void tags() {  // names above the nearest rivals
  for (int i = 0; i < racers.size(); i++) {
    if (i == me) continue;
    float d = distance(racers[i].car.position(), racers[me].car.position());
    if (d > 45) continue;
    vec3 p = onScreen(racers[i].car.position() + vec3(0, 1.5, 0));
    if (p.z < 3) continue;
    drawOpacity(clamp((45 - d) / 15, 0.0, 1.0) * clamp((p.z - 3) / 4, 0.0, 1.0));
    words(racers[i].name, p.x, p.y, clamp(200 / p.z, 14.0, 24.0), CREAM, "center", 0.6);
    drawOpacity(1);
  }
}

void popups(float dt) {
  for (int i = notes.size() - 1; i >= 0; i--) {
    notes[i].age += dt;
    if (notes[i].age > 1.9) { notes.removeAt(i); continue; }
    float a = notes[i].age, in = min(1.0, a * 7);
    drawOpacity(min(1.0, (1.9 - a) * 3) * in);
    title(notes[i].text, W / 2 + (1 - in) * 70, 172 + (notes.size() - 1 - i) * 40, 32, notes[i].color, "center");
    drawOpacity(1);
  }
  if (wrong > 0.8 && mod(time(), 0.7) < 0.45) title("Wrong way", W / 2, 330, 64, PINK, "center");
  if (flash > 0) { drawOpacity(flash); drawFade(0, 0, W, 180, "#fff3dc", "#fff3dc00", true); drawOpacity(1); flash -= dt * 1.5; }
}

bool iconPause() {
  float x = W - 74, y = 18;
  drawBox(x, y, 46, 46, "#120b1cb0", 12);
  drawBox(x + 14, y + 13, 6, 20, CREAM, 2);
  drawBox(x + 26, y + 13, 6, 20, CREAM, 2);
  return tapped(x - 10, y - 14, 80, 70) || keyPressed("escape") || keyPressed("p");
}

void leave(string to) { leaving = to; freeze(false); paused = false; playSound("whoosh", 0.5); }

void pauseMenu() {
  drawBox(0, 0, W, 720, "#120b1cb0");
  title("Paused", W / 2, 150, 72, CREAM, "center");
  int count = usingTouch() ? 6 : 5;
  if (navY != 0) { pick = (pick + navY + count) % count; playSound("click", 0.25, 1.3); }
  float x = W / 2 - 180;
  bool quiet = load("mute") > 0.5;
  if (button(0, "Keep driving", x, 190, 360, 60) || backKey || keyPressed("p")) { paused = false; freeze(false); return; }
  if (button(1, "Start again", x, 260, 360, 60)) { leave(trackId(track)); return; }
  if (button(2, bonnet ? "Camera: bonnet" : "Camera: behind", x, 330, 360, 60)) { bonnet = !bonnet; save("bonnet", bonnet ? 1 : 0); cameraView(bonnet ? "bonnet" : "third"); }
  if (button(3, quiet ? "Music: off" : "Music: on", x, 400, 360, 60)) { save("mute", quiet ? 0 : 1); music(); }
  if (button(4, "Back to the garage", x, 470, 360, 60)) { leave("menu"); return; }
  if (usingTouch() && button(5, "Touch controls", x, 540, 360, 60)) openTouchSettings();
  words(usingTouch() ? "Hold Drift in a corner, let go for a boost" : "Arrows drive   Space drift   Shift nitro   V camera   R back to the road", W / 2, 650, 20, CREAM, "center");
}

// ---------------------------------------------------------------- fly-over, countdown, results
void flyOver(float dt) {
  int shot = int(t / 2.4);
  float f = t / 2.4 - shot, s = startAt;
  if (shot == 0) cameraFrom(roadPoint(s + 330 - f * 60, -14) + vec3(0, 22 - f * 5, 0), roadPoint(s + 210 - f * 70, 0) + vec3(0, 2, 0));
  else if (shot == 1) cameraFrom(roadPoint(s + 46 - f * 16, 5.5) + vec3(0, 4.5 - f, 0), roadPoint(s - 8, 0) + vec3(0, 1, 0));
  else {
    vec3 p = racers[me].car.position();
    vec3 d = roadDirection(s), r = cross(d, vec3(0, 1, 0));
    cameraFrom(p + d * (5.2 - f * 2.0) + r * (2.6 + f * 1.4) + vec3(0, 0.5 + f * 0.5, 0), p + vec3(0, 0.1, 0));
  }
  float in = min(1.0, t * 2), out = clamp((7.0 - t) * 3, 0.0, 1.0);
  drawOpacity(in * out);
  drawFade(0, 470, W, 250, "#120b1c00", "#120b1ce0", true);
  string head = mode == 1 ? "Championship, race " + to_string(int(load("stage")) + 1) + " of 3" : mode == 2 ? "Time trial" : "Race";
  words(head, 74 - (1 - in) * 60, 572, 24, GOLD, "left", 0.5);
  title(trackName(track), 70 - (1 - in) * 120, 640, 76, CREAM);
  words(trackBlurb(track), 74, 678, 22, CREAM);
  drawOpacity(1);
  if (t > 7.1 || okKey || (t > 0.5 && tapped(0, 0, W, 720))) {
    phase = 1;
    t = 0;
    cameraReset();
    cameraView(bonnet ? "bonnet" : "third");
  }
}

void countdown(float dt) {
  int n = 3 - int((t - 0.6) / 0.9);
  if (t < 0.6) n = 4;
  if (n != lastBeep && n <= 3 && n > 0) playSound("beep", 0.8);
  lastBeep = n;
  // three lamps
  for (int i = 0; i < 3; i++) {
    float x = W / 2 - 96 + i * 96;
    drawBox(x - 40, 150, 80, 80, "#120b1ce0", 40);
    drawBox(x - 30, 160, 60, 60, 3 - n >= i && n < 4 ? "#ff3a2e" : "#4a2a35", 30);
  }
  words(usingTouch() ? "Tap Nitro just before green for a flying start" : "Press Space just before green for a flying start", W / 2, 272, 21, CREAM, "center");
  if (n <= 0) {
    phase = 2;
    t = 0;
    raceTime = lapTime = 0;
    playSound("horn", 0.7);
    playSound("beep", 0.9, 2);
    playSound("cheer", 0.35);
    for (int i = 0; i < racers.size(); i++) {
      racers[i].car.holdCar(false);
      if (i != me) racers[i].car.autoDrive(racers[i].skill);
    }
    if (rocket > 0) { racers[me].car.boost(0.5, 1.3); note("Flying start!", GOLD); style += 50; }
  }
}

void results(float dt) {
  Object car = racers[me].car;
  orbit += dt * 14;
  vec3 p = car.position(), d = car.forward(), r = car.right();
  float a = radians(orbit + 200);
vec3 eye = p + d * (cos(a) * -6.5) + r * (sin(a) * 6.5) + vec3(0, 1.7, 0), side = normalize(cross(p - eye, vec3(0, 1, 0)));
  float room = t < 1.4 ? 0.0 : min(1.0, (t - 1.4) * 1.5) * clamp((W - 760) / 260, 0.0, 1.0) * 2.3;  // the table is on the left, the car on the right
  cameraFrom(eye, p + vec3(0, 0.3, 0) - side * room);
  if (t < 1.4) {
    int q = racers[me].place;
    string s = mode == 2 ? (newRecord ? "New record!" : "Finished") : to_string(q) + suffix[q - 1] + (q == 1 ? "  Winner!" : "");
    float in = min(1.0, t * 5);
    title(s, W / 2, 300, 60 + 60 * in, q == 1 ? GOLD : CREAM, "center");
    return;
  }
  shown += dt;
  bool cup = mode == 1, last = cup && int(load("stage")) >= 3;
  float w = min(620.0, W - 120), x = 60, y = 128;
  if (mode == 2) {
    title("Time trial", x, 96, 56, CREAM);
    panel(x, y, w, 200);
    words("Best lap today", x + 34, y + 58, 26, CREAM);
    words(clockText(raceBest), x + w - 34, y + 58, 30, newRecord ? GOLD : CREAM, "right");
    words("Record", x + 34, y + 112, 26, CREAM);
    words(clockText(record), x + w - 34, y + 112, 30, GOLD, "right");
    words(newRecord ? "Your ghost now drives this lap" : "Your ghost keeps its lap", x + 34, y + 166, 22, TEAL);
  } else {
    vector<int> rows;
    if (resultPage == 0) for (int i = 0; i < order.size(); i++) rows.push_back(order[i]);
    else for (int i = 0; i < racers.size(); i++) {  // the cup so far
      int at = 0;
      while (at < rows.size() && racers[rows[at]].points >= racers[order[i]].points) at++;
      rows.insertAt(at, order[i]);
    }
    int mine = rows.indexOf(me) + 1;
    title(resultPage == 0 ? "Results" : last ? (mine == 1 ? "You won the cup!" : "The cup is over") : "The cup so far", x, 96, 56, resultPage == 1 && last && mine == 1 ? GOLD : CREAM);
    if (resultPage == 1 && last && mine == 1 && mod(shown, 0.9) < dt) burst("confetti", p + vec3(random(-4, 4), 4, random(-4, 4)), 2);
    for (int k = 0; k < rows.size(); k++) {
      int i = rows[k];
      float slide = max(0.0, 1 - shown * 4 + k * 0.3), yy = y + k * 50, xx = x - slide * slide * 300;
      drawOpacity(1 - min(1.0, slide));
      panel(xx, yy, w, 44, i == me ? "#ff2e6ed8" : "#120b1cd0");
      title(to_string(k + 1), xx + 40, yy + 32, 28, k == 0 ? GOLD : CREAM, "center");
      drawStyle(0.2);
      drawBox(xx + 70, yy + 9, 14, 26, racers[i].color, 3);
      drawStyle();
      words(racers[i].name, xx + 104, yy + 31, 25, CREAM, "left", 0.5);
      if (resultPage == 0) words(k == 0 ? clockText(racers[i].finish) : "+" + clockText(racers[i].finish - racers[rows[0]].finish), xx + w - 24, yy + 31, 22, CREAM, "right");
      else words(to_string(racers[i].points) + " points", xx + w - 24, yy + 31, 22, CREAM, "right");
      drawOpacity(1);
    }
  }
  float gy = mode == 2 ? 350 : 544;
  if (resultPage == 0) {
    words("Prize  " + money(reward - style) + "    Style  " + money(style), x + 14, gy + 20, 23, GOLD, "left", 0.5);
    words("In the bank  " + money(cash + reward), x + 14, gy + 50, 20, CREAM);
  }
  if (navX != 0) { pick = clamp(pick + navX, 0, 1); playSound("click", 0.25, 1.3); }
  string first = cup ? (resultPage == 0 ? "The cup" : last ? "Garage" : "Next race") : "Race again";
  if (button(0, first, x, 622, 260, 60, 30)) {
    if (cup && resultPage == 0) { resultPage = 1; shown = 0; if (last) playSound("win", 0.6); }
    else if (cup) leave(last ? "menu" : trackId(int(load("stage"))));
    else leave(trackId(track));
    return;
  }
  if (!(cup && last && resultPage == 1) && button(1, "Garage", x + 284, 622, 220, 60, 30)) leave("menu");
}

void start() { showTouchSettings(false); start_race(); }

void update(float dt) {
  readKeys();
  if (paused) { pauseMenu(); if (!paused || leaving != "") okKey = false; }
  else {
    t += dt;
    if (rocket > 0) rocket -= dt;
    if (phase == 1 && (keyPressed("space") || keyPressed("n") || keyPressed("shift"))) rocket = t > 2.2 ? 0.55 : 0;
    progress(dt);
    places();
    if (phase == 0) flyOver(dt);
    else if (phase == 1) countdown(dt);
    else if (phase == 2) {
      raceTime += dt;
      lapTime += dt;
      rivals(dt);
      things(dt);
      tricks(dt);
      ghosts(dt);
      if (keyPressed("r")) racers[me].car.resetCar();
      if (keyPressed("v")) { bonnet = !bonnet; save("bonnet", bonnet ? 1 : 0); cameraView(bonnet ? "bonnet" : "third"); }
      if (t < 1) title("Go!", W / 2, 260, 120 + t * 50, GOLD, "center");
    } else results(dt);
    if (phase == 1 || phase == 2) {
      tags();
      board();
      map();
      dial();
      driftMeter();
      popups(dt);
      if (iconPause() && leaving == "") { paused = true; pick = 0; okKey = false; freeze(true); }
    }
  }
  fade = leaving != "" ? min(1.2, fade + dt * 3) : max(0.0, fade - dt * 1.5);
  if (fade > 0) { drawOpacity(min(1.0, fade)); drawBox(0, 0, W, 720, INK); drawOpacity(1); }
  if (leaving != "" && fade >= 1.15) loadScene(leaving);
}
