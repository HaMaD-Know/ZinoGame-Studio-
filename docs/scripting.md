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

## The language

You can use `int`, `float`, `double`, `bool`, `string`, `vec3`, `Object`, `vector`, `struct`, `enum`, `const`, `auto`, functions with default values and references, `if`, `switch` and all loops, including `for (Object o : list)`. Pointers, lambdas, inheritance and your own templates are left out.

All scripts are valid C++. In the Studio they run on the engine's own virtual machine, which stops a script that loops forever and explains it instead of freezing. A native build uses your compiler and the generated `zino.h`.

Every function is listed in the Studio under **Code**, **Reference**. `zino_player --header` prints the same list as a C++ header.
