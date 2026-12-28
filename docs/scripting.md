# Scripting in C++

A script belongs to one or more objects. Each object runs its own copy, so global variables in a script are private to that object. Object functions without a name in front, such as `move(0, 1, 0)`, act on the object the script is on.

```cpp
#include "zino.h"

float speed = 90;

void update(float dt) {     // every frame
  turn(speed * dt);
}

void onTrigger(Object other) {   // something entered this trigger zone
  if (other != player()) return;
  addScore(1);
  playSound("coin");
  destroy();
}
```

## Events

Write any of these functions and the engine calls them.

| Function | When |
|---|---|
| `void start()` | Once, when the object appears |
| `void update(float dt)` | Every frame. `dt` is the time since the last one, in seconds |
| `void onCollision(Object other)`, `void onCollisionEnd(Object other)` | A solid object is touched, or no longer touched |
| `void onTrigger(Object other)`, `void onTriggerEnd(Object other)` | The same for trigger zones |
| `void onKey(string key)` | A key or touch button is pressed |
| `void onClick()` | The object is clicked or tapped |
| `void onMessage(string message)` | Another script called `broadcast` or `send` |
| `void onDestroy()` | Just before the object disappears |
| `void onButton(string name)` | A button of a screen is clicked |
| `void onChange(string name, float value)` | A slider or switch of a screen is moved |
| `void onScreen(string name)` | A screen opens |

## Waiting

`wait(seconds)` pauses only the function it is in, so a sequence reads from top to bottom:

```cpp
void start() {
  while (true) {
    glideTo(position() + vec3(0, 4, 0), 2);   // two seconds up
    wait(1);
    glideTo(position() - vec3(0, 4, 0), 2);
    wait(1);
  }
}
```

## Screens

Menus and displays are made in the **UI** tab of the Studio. Most of a menu needs no script: every button can open or close a screen, start again, go to a scene or hold a key down. For the rest, scripts call screens and the things on them by name:

```cpp
void onButton(string name) {
  if (name == "Buy") {
    changeShared("coins", -10);
    setUiText("Shop title", "Thank you!");
    animateUi("Shop title", "pop");       // pop, shake, jump, flash
    enableUi("Buy", shared("coins") >= 10);
  }
}

void onChange(string name, float value) {
  if (name == "Hard") setShared("hard", value);   // switches are 0 or 1
}
```

`showScreen("Shop")` and `hideScreen("Shop")` open and close, `hideScreen()` closes the menu on top, `goToStart()` returns to the first scene and its main menu. `win` and `lose` open the screens made for them.

Words can hold values in curly brackets: `{score}`, `{time}`, `{speed}`, `{title}` (the words given to `win` or `lose`), `{scene}`, and any value set with `setShared` or kept with `save`, for example `{lives}`. `{time:lap}` writes 1:23.45, `{health:%}` a percentage and `{speed:1}` one decimal. Bars and dials follow a value the same way, so `changeShared("lives", -1)` is all a row of hearts needs.

A screen can make the game wait. Then `update` and `wait` stand still, but `onButton`, `onChange` and `onScreen` still run.

## Animations

Make an animation in the Studio: select an object, then choose **New** under **Animations**. Move the playhead, change the object, and a key appears. Events on the timeline arrive in `onMessage`.

```cpp
void onTrigger(Object other) {
  find("Door").playAndWait("Open");   // waits until it has finished once
  setAnimationSpeed(2);
  play("Idle");                       // "" stops
}
```

`isPlaying("Open")` tells whether it is running. Bots also know `"wave"`, `"dance"`, `"cheer"` and `"sit"`.

## Working together

- `find("Door")` gets an object by name, `findTag("enemy")` the nearest one with a tag.
- `broadcast("open")` reaches `onMessage` in every script.
- `setShared("keys", 3)` and `shared("keys")` hold numbers all scripts can use.
- `save("best", 12)` and `load("best")` keep numbers after the game closes.

## Drawing on the screen

Menus, dials and maps are drawn anew in every `update`. The screen is always 720 units high, `screenWidth()` tells how wide it is, and (0, 0) is the top left corner.

```cpp
void update(float dt) {
  drawBox(40, 40, 260, 60, "#00000090", 12);            // see-through black, round corners
  drawText("Lap 2", 60, 82, 36, "gold");
  drawRing(1180, 600, 80, 10, "white", -130, 40);       // part of a ring, in degrees from the top
  if (tapped(40, 40, 260, 60)) playSound("click");
}
```

`drawStyle(0.2, 0.5, 0.8)` makes the next things lean, gives them a shadow and thicker letters. `freeze()` stops everything except scripts, which is what a pause menu needs.

## Touch controls

On phones and tablets every game gets controls by itself: cars have arrows, gas, brake, drift and nitro; characters have a joystick and a jump button. `addButton("Fire", "f")` adds more. A small button at the top right opens the settings, where players drag the buttons to new places, change their size and how see-through they are, swap sides, and choose arrows or a joystick, automatic gas or pedals. The choices are kept with the game's saved numbers.

If your game has its own menu, hide the small button with `showTouchSettings(false)` and call `openTouchSettings()` from your menu.

## Roads and arcade cars

A scene can have one main road. Scripts ask it for places: `roadPoint(120, 3)` is 120 metres along and 3 metres to the right.

```cpp
void start() {
  Object rival = find("Rival");
  rival.holdCar();            // wait at the line
  wait(3);
  rival.holdCar(false);
  rival.autoDrive(0.9);       // the computer drives: 0.5 = careful, 1 = very well
}
void update(float dt) {
  setLabel("Speed", int(player().carSpeed()));
  if (player().driftLevel() == 3) showMessage("Let go!", 0.2);
}
```

Arcade cars drift with Space, use nitro with Shift and always find back to the road. `setCarStyle("steering", 0.7)` makes a car calmer to steer and slide, 1.4 sharper. 800 Rush, on the start page, is built from these parts; its scripts are in `studio/games/rush`.

## Recordings and online

An arcade car can record its drive and drive it again, exactly as it was. A recording is a text of about 9 kilobytes for 40 seconds.

```cpp
player().record(true);                      // from now on
string run = player().recording();          // the drive so far
if (ghost.loadRecording(run)) ghost.playRecording(0, 1);   // from the beginning, at normal speed
```

`recordingTime()` and `recordingLength()` say where it is; `playRecording(12, 0)` shows one moment. `crashes()` counts hard knocks.

A game with a challenge can ask its online service. Add fields, send, and read the answer when it arrives:

```cpp
void start() {
  onlineAddText("level", "ghat");
  online("begin");
}
void onMessage(string what) {
  if (what == "online" && onlineText("answer") == "begin") showMessage("Players: " + to_string(onlineCount("ghosts")));
}
```

`onlineNumber("rows.0.score")` reads a number inside lists and objects, `onlineText` a text. `askText("Your name", "", 16)` lets the player type; `isTyping()` is true until they finish, then `typedText()` has it. [The 3-day challenge](challenge.md) explains the service.

## The language

You can use `int`, `float`, `double`, `bool`, `string`, `vec3`, `Object`, `vector`, `struct`, `enum`, `const`, `auto`, functions with default values and references, `if`, `switch` and all loops, including `for (Object o : list)`. Pointers, lambdas, inheritance and your own templates are left out.

All scripts are valid C++. In the Studio they run on the engine's own virtual machine, which stops a script that loops forever and explains it instead of freezing. A native build uses your compiler and the generated `zino.h`.

Every function is listed in the Studio under **Code**, **Reference**. `zino_player --header` prints the same list as a C++ header.
