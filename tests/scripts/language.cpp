#include "zino.h"
// Everything here must print the same text in the script VM and when built by a real C++ compiler.
enum Mode { Idle, Chase = 5, Flee };
enum class Color { Red, Green = 3, Blue };
struct Item {
  string name = "none";
  int count = 1;
  vec3 pos;
  vector<int> tags;
  void add(int n) { count += n; tags.push_back(n); }
  int total() { int s = count; for (int t : tags) s += t; return s; }
  bool isBig() { return total() > 10; }
};
struct Bag { vector<Item> items; float weight = 2.5; };

int counter = 0;
const int LIMIT = 3;
float speed = 2.5, half = 1;
string title = "Zino";
vector<int> numbers = {5, 3, 9, 1};
Bag bag;
Mode mode = Chase;

int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
int tick() { counter++; return counter; }
void swapThem(int& a, int& b) { int t = a; a = b; b = t; }
void fill(vector<int>& v, int n) { for (int i = 0; i < n; i++) v.push_back(i * i); }
float average(const vector<int>& v) { if (v.empty()) return 0; float s = 0; for (int x : v) s += x; return s / v.size(); }
string grade(int p) {
  switch (p / 10) {
    case 10:
    case 9: return "A";
    case 8: return "B";
    case 7: { string s = "C"; return s; }
    default: break;
  }
  return "F";
}
int scaled(int v, int by = 3) { return v * by; }

void start() {
  // numbers
  print(7 / 2, -7 / 2, -7 % 3, 7.0 / 2, 1 + 2 * 3 - 4, (1 + 2) * 3);
  print(2147483647 + tick() * 0, 5 & 3, 5 | 3, 5 ^ 3, ~5, 1 << 10, -64 >> 3);
  int whole = 7.9;
  float f = 1 / 2, g = 1 / 2.0f;
  print(whole, f, g, int(-2.7), (int)3.99, static_cast<int>(2.5));
  int a = 5;
  int b = a++ + 10, c = ++a * 2;
  print(a, b, c);

  a += 4; a -= 1; a *= 3; a /= 2; a %= 7; a <<= 3; a |= 1; a ^= 2; a &= 255;
  print(a);
  float q = 10; q /= 4; q *= 2; q -= 0.5; q++;
  print(q, half / 3);
  // logic and flow
  print(true && false, true || false, !true, 3 > 2, 3 >= 3, 2 != 2, 1 < 2 && 2 < 3 || false);
  if (tick() == 99 && tick() > 0) print("no");
  print("ticks", counter);
  int n = 0;
  while (true) { n++; if (n == 3) continue; if (n > 6) break; }
  do { n += 10; } while (n < 40);
  for (int i = 0, j = 10; i < j; i++) n += i;
  print(n);
  for (int i = 10; i > 0; i -= 3) { if (i == 4) continue; print("i", i); }
  int x = 1;
  { int x = 2; x++; print("inner", x); }
  print("outer", x, fib(15), scaled(4), scaled(4, 5));
  print(grade(100), grade(85), grade(71), grade(12));
  // text
  string s = title + " " + "Engine";
  s += "!";
  print(s, s.size(), s.substr(5), s.substr(0, 4), s.contains("gin"), s.upper(), s.lower(), s.empty());
  print("Score: " + str(12) + " / " + str(3.5) + " " + str(true), s == "Zino Engine!", s != title, title < s);
  print(string("n") + 5, 1.0 / 3, 100000.0, -0.0001, 1e6);
  // vectors
  numbers.push_back(7);
  numbers[0] = 50; numbers[1] += 5; numbers[2]++;
  vector<int> copy = numbers;
  copy.pop_back(); copy[0] = -1;
  print(numbers.size(), numbers[0], numbers[1], numbers[2], copy.size(), copy[0], numbers.back(), numbers.front());
  numbers.sort();
  for (int v : numbers) print(v);
  for (auto& v : numbers) { v *= 2; if (v > 20) break; }
  print(numbers[0], numbers[1], numbers[4], numbers.indexOf(14), numbers.contains(3));
  numbers.removeAt(0); numbers.insertAt(1, 77);
  print(numbers.size(), numbers[1], average(numbers));
  vector<vector<int>> grid;
  for (int r = 0; r < 3; r++) { vector<int> row; for (int k = 0; k < 3; k++) row.push_back(r * 3 + k); grid.push_back(row); }
  grid[1][2] = 42; grid[2][0]--;
  print(grid[1][2], grid[2][0], grid[0].size(), grid.size());
  vector<float> zeros(4, 1.5);
  vector<string> words{"b", "a", "c"};
  words.sort();
  print(zeros.size(), zeros[3], words[0] + words[1] + words[2]);
  vector<int> sq;
  fill(sq, 5);
  print(sq.size(), sq[4]);
  int l = 1, r = 2;
  swapThem(l, r);
  swapThem(sq[0], sq[4]);
  print(l, r, sq[0], sq[4]);
  // structs
  Item it;
  it.name = "gold"; it.add(5); it.add(7); it.pos.y = 3; it.pos.y += 1.5;
  Item it2 = it;
  it2.name = "silver"; it2.tags.clear();
  Item it3{"gem", 4, vec3(1, 2, 3)};
  print(it.name, it.total(), it.isBig(), it.pos, it2.name, it2.total(), it3.name, it3.pos, it3.isBig());
  bag.items.push_back(it); bag.items.push_back(it3);
  bag.items[1].count = 9; bag.items[1].add(1); bag.items[0].pos.x = 7;
  print(bag.items.size(), bag.items[1].total(), bag.items[0].pos.x, bag.weight, it3.count);
  // vec3
  vec3 p = vec3(1, 2, 3), up{0, 1, 0};
  p += up * 2; p.x *= 4; p = -p + 2 * up - vec3(1) / 2;
  print(p, p.x + p.y, p == up, vec3());
  // enums, conversions
  print(mode == Chase, int(mode), int(Flee), Color::Blue == Color::Blue, mode == Idle ? "idle" : "busy");
  bool flag = 3; int fromBool = flag + 1; auto autoVar = 2.5f; auto count = 3;
  print(flag, fromBool, autoVar * count, LIMIT, 0x1F);
  cout << "cout " << 5 << " " << 2.5 << " " << title << endl;
  float total = 0;
  for (int i = 0; i < 1000; i++) total += 0.1f * i;
  print(total);
  for (string side : {"L", "R"}) print(side + "1");
  for (float f : {1.0, 2.5, 3.0}) total = f;
  print(total);
}
