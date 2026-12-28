// Lexer, parser and typed code generator for Zino C++.
#include <cctype>
#include <cstdlib>
#include "script/ops.h"
#include "script/script.h"

namespace zino::script {
namespace {

struct Err { int line, col; std::string msg; };
enum Tk { END, ID, NUM_I, NUM_F, STR, PUNCT };
struct Token { Tk t = END; std::string s; double n = 0; int line = 1, col = 1; };

std::vector<Token> lex(const std::string& src) {
  std::vector<Token> out;
  size_t i = 0;
  int line = 1;
  size_t ls = 0;
  auto col = [&] { return int(i - ls) + 1; };
  static const char* ops[] = {"<<=", ">>=", "...", "->", "::", "++", "--", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>"};
  while (i < src.size()) {
    char c = src[i];
    if (c == '\n') { line++; i++; ls = i; continue; }
    if (isspace((unsigned char)c)) { i++; continue; }
    if (c == '#') {  // #include and #pragma are harmless; everything else would change the program
      size_t e = src.find('\n', i);
      std::string d = src.substr(i, e == std::string::npos ? e : e - i);
      if (d.find("include") == std::string::npos && d.find("pragma") == std::string::npos) throw Err{line, col(), "Only #include is supported here. Use 'const' for constants."};
      i = e == std::string::npos ? src.size() : e;
      continue;
    }
    if (c == '/' && i + 1 < src.size() && src[i + 1] == '/') { while (i < src.size() && src[i] != '\n') i++; continue; }
    if (c == '/' && i + 1 < src.size() && src[i + 1] == '*') {
      int l0 = line, c0 = col();
      for (i += 2;; i++) {
        if (i + 1 >= src.size()) throw Err{l0, c0, "This comment is never closed. Add */"};
        if (src[i] == '\n') { line++; ls = i + 1; }
        if (src[i] == '*' && src[i + 1] == '/') { i += 2; break; }
      }
      continue;
    }
    Token t;
    t.line = line;
    t.col = col();
    if (isalpha((unsigned char)c) || c == '_') {
      size_t b = i;
      while (i < src.size() && (isalnum((unsigned char)src[i]) || src[i] == '_')) i++;
      t.t = ID;
      t.s = src.substr(b, i - b);
    } else if (isdigit((unsigned char)c) || (c == '.' && i + 1 < src.size() && isdigit((unsigned char)src[i + 1]))) {
      size_t b = i;
      bool fl = false;
      if (c == '0' && i + 1 < src.size() && (src[i + 1] == 'x' || src[i + 1] == 'X')) {
        i += 2;
        while (i < src.size() && isxdigit((unsigned char)src[i])) i++;
        t.n = double(strtoull(src.substr(b, i - b).c_str(), nullptr, 16));
      } else {
        while (i < src.size() && (isdigit((unsigned char)src[i]) || src[i] == '.')) { fl |= src[i] == '.'; i++; }
        if (i < src.size() && (src[i] == 'e' || src[i] == 'E')) { fl = true; i++; if (i < src.size() && (src[i] == '+' || src[i] == '-')) i++; while (i < src.size() && isdigit((unsigned char)src[i])) i++; }
        t.n = strtod(src.substr(b, i - b).c_str(), nullptr);
        if (i < src.size() && (src[i] == 'f' || src[i] == 'F')) {
          if (!fl) throw Err{line, col(), "Write " + src.substr(b, i - b) + ".0f (C++ needs the decimal point before f)"};
          i++;
        }
      }
      if (i < src.size() && (isalpha((unsigned char)src[i]) || src[i] == '_')) throw Err{line, t.col, "Names can't start with a digit"};
      t.t = fl ? NUM_F : NUM_I;
      if (!fl && t.n > 2147483647.0) throw Err{line, t.col, "This number is too big for an int"};
    } else if (c == '"') {
      i++;
      t.t = STR;
      for (;; i++) {
        if (i >= src.size() || src[i] == '\n') throw Err{line, t.col, "This text is missing its closing \""};
        if (src[i] == '"') { i++; break; }
        if (src[i] == '\\' && i + 1 < src.size()) { i++; char e = src[i]; t.s += e == 'n' ? '\n' : e == 't' ? '\t' : e == '0' ? '\0' : e; }
        else t.s += src[i];
      }
    } else if (c == '\'') throw Err{line, t.col, "Use double quotes for text: \"like this\""};
    else {
      t.t = PUNCT;
      for (auto o : ops) if (src.compare(i, strlen(o), o) == 0) { t.s = o; break; }
      if (t.s.empty()) {
        if (!strchr("+-*/%=<>!&|^~?:;,.(){}[]", c)) throw Err{line, t.col, std::string("Unexpected character '") + c + "'"};
        t.s = std::string(1, c);
      }
      i += t.s.size();
    }
    out.push_back(std::move(t));
  }
  Token e;
  e.line = line;
  e.col = col();
  out.push_back(e);
  return out;
}

struct Expr;
using E = std::unique_ptr<Expr>;
struct Expr {
  enum K { Num, Flt, Lit, Boo, Null, Name, Un, Post, Bin, Assign, Cond, Call, Member, Method, Index, Cast, Ctor, InitList } k;
  Token at;
  std::string s;
  double n = 0;
  Type type = -1;
  std::vector<E> c;
  Type known = -1;  // result type once it has been worked out
};
struct Stmt;
using S = std::unique_ptr<Stmt>;
struct Var { Type type; std::string name; E init; Token at; bool isConst = false; bool byParen = false; };
struct Stmt {
  enum K { Block, Exp, Decl, If, While, DoWhile, For, Range, Switch, Case, Break, Continue, Return, Empty } k;
  Token at;
  std::vector<S> body;
  std::vector<Var> vars;
  E a, b;
  bool ref = false, isConst = false;
};
struct Fn { std::string name; Type ret; struct P { Type type; std::string name; bool ref, isConst; E def; }; std::vector<P> params; S body; Token at; int owner = -1, index = -1; };
struct StructDef { std::string name; std::vector<Var> fields; };

const char* kKind[] = {"void", "bool", "int", "float", "string", "vec3", "Object"};
constexpr Type AUTO = -2, STREAM_T = Stream;

struct Compiler {
  const Api& api;
  std::vector<Diagnostic>& errors;
  std::vector<Token> t;
  size_t p = 0;
  Program& pr;
  std::vector<Fn> fns;
  std::vector<StructDef> structs;
  std::vector<Var> globals;
  std::unordered_map<std::string, Type> typeNames;
  std::unordered_map<std::string, int> fnByName, globalByName;
  std::unordered_map<std::string, int> enums;

  Compiler(const Api& a, std::vector<Diagnostic>& e, Program& pr) : api(a), errors(e), pr(pr) {
    for (int k = 0; k <= Object; k++) pr.types.push_back({Kind(k), -1, kKind[k]});
    // slots 7..10 mirror the remaining kinds, so built-in kinds and type numbers agree
    pr.types.push_back({List, -1, "vector"});
    pr.types.push_back({Struct, -1, "struct"});
    pr.types.push_back({Stream, -1, "cout"});
    pr.types.push_back({Any, -1, "any"});
    typeNames = {{"void", Void}, {"bool", Bool}, {"int", Int}, {"float", Float}, {"double", Float}, {"string", String}, {"vec3", Vec}, {"Object", Object}, {"size_t", Int}};
  }

  // ---- token helpers
  const Token& cur() const { return t[p]; }
  const Token& peek(int n = 1) const { return t[std::min(p + n, t.size() - 1)]; }
  bool is(const char* s) const { return (cur().t == PUNCT || cur().t == ID) && cur().s == s; }
  bool take(const char* s) { if (is(s)) { p++; return true; } return false; }
  [[noreturn]] void fail(const Token& a, const std::string& m) { throw Err{a.line, a.col, m}; }
  static std::string show(const Token& k) { return k.t == END ? "the end of the script" : k.t == STR ? "\"" + k.s + "\"" : k.t == NUM_I || k.t == NUM_F ? numberText(float(k.n)) : "'" + k.s + "'"; }
  void need(const char* s, const char* ctx) {
    if (take(s)) return;
    // a missing ';' is best reported at the end of the previous token's line
    if (!strcmp(s, ";") && p > 0 && t[p - 1].line < cur().line) fail(t[p - 1], "Missing ';' at the end of this line");
    fail(cur(), std::string("Expected '") + s + "' " + ctx + ", but found " + show(cur()));
  }
  std::string ident(const char* what) {
    if (cur().t != ID) fail(cur(), std::string("Expected ") + what + ", but found " + show(cur()));
    static const char* kw[] = {"if", "else", "for", "while", "do", "return", "break", "continue", "switch", "case", "default", "true", "false", "struct", "class", "new", "delete", "const", "auto", "enum", "int", "float", "bool", "void", "string", "double"};
    for (auto k : kw) if (cur().s == k) fail(cur(), "'" + cur().s + "' is a C++ keyword, so it can't be used as " + what);
    return t[p++].s;
  }
  std::string tname(Type ty) const { return ty == AUTO ? "auto" : ty < 0 ? "?" : pr.types[ty].name; }
  Kind kind(Type ty) const { return pr.types[ty].kind; }
  Type listOf(Type e) {
    for (size_t i = 0; i < pr.types.size(); i++) if (pr.types[i].kind == List && pr.types[i].elem == e) return Type(i);
    pr.types.push_back({List, e, "vector<" + tname(e) + ">"});
    return Type(pr.types.size() - 1);
  }

  // ---- types
  bool atType() const {
    if (cur().t != ID) return false;
    const std::string& s = cur().s;
    if (s == "const" || s == "constexpr" || s == "auto" || s == "vector" || s == "static" || s == "unsigned" || s == "long" || s == "char") return true;
    if (s == "std" && peek().s == "::") return peek(2).s == "string" || peek(2).s == "vector";
    auto it = typeNames.find(s);
    if (it == typeNames.end()) return false;
    const Token& n = peek();  // "vec3(…)" and "int(…)" are expressions
    return n.t == ID || n.s == "&" || n.s == "*" || n.s == ">" || n.s == ",";
  }
  Type parseType(bool* isConst = nullptr) {
    while (is("const") || is("constexpr") || is("static")) { if (isConst && !is("static")) *isConst = true; p++; }
    if (is("std") && peek().s == "::") p += 2;
    const Token& a = cur();
    if (a.t != ID) fail(a, "Expected a type like int, float, bool, string, vec3 or Object, but found " + show(a));
    if (a.s == "unsigned" || a.s == "long" || a.s == "char" || a.s == "short") fail(a, "'" + a.s + "' isn't available in Zino scripts. Use int, float or string.");
    if (a.s == "class") fail(a, "Use 'struct' instead of 'class'");
    p++;
    Type r;
    if (a.s == "auto") r = AUTO;
    else if (a.s == "vector") {
      need("<", "after vector");
      r = parseType();
      if (r == Void || r == AUTO) fail(a, "A vector needs an element type, like vector<int>");
      if (is(">>")) { t[p].s = ">"; }  // vector<vector<int>>
      else need(">", "after the vector's element type");
      r = listOf(r);
    } else {
      auto it = typeNames.find(a.s);
      if (it == typeNames.end()) fail(a, "Unknown type '" + a.s + "'");
      r = it->second;
    }
    if (is("const")) p++;
    if (is("*")) fail(cur(), "Pointers aren't needed in Zino scripts. Use the value directly; Object already refers to a thing in your game.");
    return r;
  }

  // ---- expressions
  E mk(Expr::K k, const Token& a) { auto e = std::make_unique<Expr>(); e->k = k; e->at = a; return e; }
  E expr() { return assignment(); }
  E assignment() {
    E l = ternary();
    static const char* as[] = {"=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="};
    for (auto o : as) if (cur().t == PUNCT && cur().s == o) {
      E e = mk(Expr::Assign, cur());
      e->s = std::string(o).substr(0, strlen(o) - 1);
      p++;
      E r = is("{") ? initList() : assignment();
      e->c.push_back(std::move(l));
      e->c.push_back(std::move(r));
      return e;
    }
    return l;
  }
  E ternary() {
    E c = binary(0);
    if (!is("?")) return c;
    E e = mk(Expr::Cond, cur());
    p++;
    e->c.push_back(std::move(c));
    e->c.push_back(expr());
    need(":", "in the ?: expression");
    e->c.push_back(assignment());
    return e;
  }
  static int prec(const Token& k) {
    if (k.t != PUNCT) return -1;
    const std::string& s = k.s;
    if (s == "||") return 1;
    if (s == "&&") return 2;
    if (s == "|") return 3;
    if (s == "^") return 4;
    if (s == "&") return 5;
    if (s == "==" || s == "!=") return 6;
    if (s == "<" || s == ">" || s == "<=" || s == ">=") return 7;
    if (s == "<<" || s == ">>") return 8;
    if (s == "+" || s == "-") return 9;
    if (s == "*" || s == "/" || s == "%") return 10;
    return -1;
  }
  int depth = 0;
  E binary(int min) {
    E l = unary();
    for (;;) {
      int q = prec(cur());
      if (q < 0 || q < min) return l;
      E e = mk(Expr::Bin, cur());
      e->s = cur().s;
      p++;
      E r = binary(q + 1);
      e->c.push_back(std::move(l));
      e->c.push_back(std::move(r));
      l = std::move(e);
    }
  }
  E unary() {
    struct Guard { int& d; ~Guard() { d--; } } g{depth};
    if (++depth > 200) fail(cur(), "This expression is nested too deeply");
    if (cur().t == PUNCT) {
      const std::string& s = cur().s;
      if (s == "-" || s == "+" || s == "!" || s == "~" || s == "++" || s == "--") {
        E e = mk(Expr::Un, cur());
        e->s = s;
        p++;
        e->c.push_back(unary());
        return e;
      }
      if (s == "&" || s == "*") fail(cur(), "Pointers ('" + s + "') aren't needed in Zino scripts. Use the variable directly.");
      if (s == "(" && peek().t == ID && typeNames.count(peek().s) && peek(2).s == ")") {  // (int)x
        E e = mk(Expr::Cast, cur());
        p++;
        e->type = parseType();
        p++;
        e->c.push_back(unary());
        return e;
      }
    }
    return postfix();
  }
  std::vector<E> args() {
    std::vector<E> a;
    need("(", "");
    if (take(")")) return a;
    for (;;) {
      a.push_back(is("{") ? initList() : expr());
      if (take(")")) return a;
      need(",", "between the values");
    }
  }
  E initList() {
    E e = mk(Expr::InitList, cur());
    need("{", "");
    if (take("}")) return e;
    for (;;) {
      e->c.push_back(is("{") ? initList() : expr());
      if (take("}")) return e;
      need(",", "between the values");
      if (take("}")) return e;
    }
  }
  E postfix() {
    E e = primary();
    for (;;) {
      if (is("[")) {
        E n = mk(Expr::Index, cur());
        p++;
        n->c.push_back(std::move(e));
        n->c.push_back(expr());
        need("]", "after the index");
        e = std::move(n);
      } else if (is(".")) {
        p++;
        Token a = cur();
        std::string name = ident("a name after '.'");
        E n = mk(is("(") ? Expr::Method : Expr::Member, a);
        n->s = name;
        n->c.push_back(std::move(e));
        if (is("(")) for (auto& x : args()) n->c.push_back(std::move(x));
        e = std::move(n);
      } else if (is("->")) fail(cur(), "Use '.' instead of '->' in Zino scripts");
      else if (is("++") || is("--")) {
        E n = mk(Expr::Post, cur());
        n->s = cur().s;
        p++;
        n->c.push_back(std::move(e));
        e = std::move(n);
      } else return e;
    }
  }
  E primary() {
    Token a = cur();
    if (a.t == NUM_I || a.t == NUM_F) { p++; E e = mk(a.t == NUM_I ? Expr::Num : Expr::Flt, a); e->n = a.n; return e; }
    if (a.t == STR) {
      p++;
      E e = mk(Expr::Lit, a);
      e->s = a.s;
      while (cur().t == STR) e->s += t[p++].s;
      return e;
    }
    if (take("(")) { E e = expr(); need(")", "to close the '('"); return e; }
    if (is("{")) return initList();
    if (is("[")) fail(a, "Functions inside expressions (lambdas) aren't supported in Zino scripts. Write a normal function instead.");
    if (a.t != ID) fail(a, "Expected a value here, but found " + show(a));
    if (a.s == "true" || a.s == "false") { p++; E e = mk(Expr::Boo, a); e->n = a.s == "true"; return e; }
    if (a.s == "nullptr" || a.s == "NULL") { p++; return mk(Expr::Null, a); }
    if (a.s == "new" || a.s == "delete") fail(a, "'" + a.s + "' isn't needed in Zino scripts. Memory is handled for you.");
    if (a.s == "sizeof" || a.s == "goto" || a.s == "try" || a.s == "throw" || a.s == "template" || a.s == "virtual") fail(a, "'" + a.s + "' isn't supported in Zino scripts");
    if (a.s == "static_cast") {
      p++;
      need("<", "after static_cast");
      E e = mk(Expr::Cast, a);
      e->type = parseType();
      need(">", "after the type");
      need("(", "after static_cast<...>");
      e->c.push_back(expr());
      need(")", "");
      return e;
    }
    if (a.s == "std" && peek().s == "::") { p += 2; return primary(); }
    if ((typeNames.count(a.s) || a.s == "vector") && peek().s != "::") {
      Type ty = parseType();
      E e = mk(Expr::Ctor, a);
      e->type = ty;
      if (is("(")) e->c = args();
      else if (is("{")) { E l = initList(); e->c = std::move(l->c); e->s = "{"; }
      else fail(cur(), "Expected '(' after the type '" + tname(ty) + "'");
      return e;
    }
    p++;
    if (is("::")) {  // enum class: Color::Red
      p++;
      std::string m = ident("a name after '::'");
      E e = mk(Expr::Name, a);
      e->s = a.s + "::" + m;
      return e;
    }
    if (is("(")) { E e = mk(Expr::Call, a); e->s = a.s; e->c = args(); return e; }
    E e = mk(Expr::Name, a);
    e->s = a.s;
    return e;
  }

  // ---- statements
  S st(Stmt::K k, const Token& a) { auto s = std::make_unique<Stmt>(); s->k = k; s->at = a; return s; }
  void varList(std::vector<Var>& out) {
    bool c = false;
    Type base = parseType(&c);
    if (is("&")) fail(cur(), "Reference variables aren't supported. Remove the '&'.");
    for (;;) {
      Var v;
      v.type = base;
      v.at = cur();
      v.isConst = c;
      v.name = ident("a variable name");
      if (is("[")) fail(cur(), "Use vector<" + tname(base) + "> " + v.name + "; instead of a fixed array");
      if (take("=")) v.init = is("{") ? initList() : expr();
      else if (is("{")) v.init = initList();
      else if (is("(")) { v.init = mk(Expr::InitList, cur()); v.init->c = args(); v.byParen = true; }
      if (base == Void) fail(v.at, "A variable can't have the type void");
      if (base == AUTO && !v.init) fail(v.at, "'auto' needs a starting value");
      out.push_back(std::move(v));
      if (!take(",")) return;
    }
  }
  S statement() {
    struct Guard { int& d; ~Guard() { d--; } } g{depth};
    if (++depth > 200) fail(cur(), "The code is nested too deeply");
    Token a = cur();
    if (is("{")) return block();
    if (take(";")) return st(Stmt::Empty, a);
    if (take("if")) {
      S s = st(Stmt::If, a);
      need("(", "after if");
      s->a = expr();
      if (s->a->k == Expr::Assign && s->a->s.empty()) fail(s->a->at, "Use == to compare. A single = changes the variable.");
      need(")", "after the condition");
      s->body.push_back(statement());
      if (take("else")) s->body.push_back(statement());
      return s;
    }
    if (take("while")) {
      S s = st(Stmt::While, a);
      need("(", "after while");
      s->a = expr();
      need(")", "after the condition");
      s->body.push_back(statement());
      return s;
    }
    if (take("do")) {
      S s = st(Stmt::DoWhile, a);
      s->body.push_back(statement());
      if (!take("while")) fail(cur(), "Expected 'while' after the do { } block");
      need("(", "after while");
      s->a = expr();
      need(")", "after the condition");
      need(";", "after do-while");
      return s;
    }
    if (take("for")) {
      need("(", "after for");
      if (atType()) {  // could be a range-for
        size_t save = p;
        bool c = false;
        Type ty = parseType(&c);
        bool ref = take("&");
        if (cur().t == ID && peek().s == ":") {
          S s = st(Stmt::Range, a);
          Var v;
          v.at = cur();
          v.type = ty;
          v.name = ident("a variable name");
          p++;
          s->ref = ref;
          s->isConst = c;
          s->vars.push_back(std::move(v));
          s->a = expr();
          need(")", "after the list");
          s->body.push_back(statement());
          return s;
        }
        p = save;
      }
      S s = st(Stmt::For, a);
      if (!is(";")) {
        if (atType()) varList(s->vars);
        else { S i = st(Stmt::Exp, cur()); i->a = expr(); s->body.push_back(std::move(i)); }
      }
      need(";", "after the first part of the for loop");
      if (s->body.empty()) s->body.push_back(st(Stmt::Empty, a));
      if (!is(";")) s->a = expr();
      need(";", "after the condition of the for loop");
      if (!is(")")) s->b = expr();
      need(")", "to close the for loop");
      s->body.push_back(statement());
      return s;
    }
    if (take("switch")) {
      S s = st(Stmt::Switch, a);
      need("(", "after switch");
      s->a = expr();
      need(")", "after the value");
      need("{", "to open the switch");
      while (!take("}")) {
        if (is("case") || is("default")) {
          S c = st(Stmt::Case, cur());
          if (take("case")) c->a = ternary(); else p++;
          need(":", "after the case");
          s->body.push_back(std::move(c));
        } else if (cur().t == END) fail(a, "This switch is missing its closing '}'");
        else s->body.push_back(statement());
      }
      return s;
    }
    if (take("break")) { need(";", "after break"); return st(Stmt::Break, a); }
    if (take("continue")) { need(";", "after continue"); return st(Stmt::Continue, a); }
    if (take("return")) {
      S s = st(Stmt::Return, a);
      if (!is(";")) s->a = is("{") ? initList() : expr();
      need(";", "after return");
      return s;
    }
    if (is("else")) fail(a, "This 'else' has no matching 'if'. Check the { } above it.");
    if (atType()) {
      S s = st(Stmt::Decl, a);
      varList(s->vars);
      need(";", "after the variable");
      return s;
    }
    if (a.t == ID && peek().t == ID && !typeNames.count(a.s)) fail(a, "Unknown type '" + a.s + "'");
    S s = st(Stmt::Exp, a);
    s->a = expr();
    need(";", "after the instruction");
    return s;
  }
  S block() {
    S s = st(Stmt::Block, cur());
    Token a = cur();
    need("{", "to open the block");
    while (!take("}")) {
      if (cur().t == END) fail(a, "This '{' is never closed. Add a '}'.");
      s->body.push_back(statement());
    }
    return s;
  }

  // ---- top level
  void function(Type ret, const std::string& name, const Token& at, int owner) {
    Fn f;
    f.ret = ret;
    f.name = name;
    f.at = at;
    f.owner = owner;
    if (ret == AUTO) fail(at, "Give the function a return type, like void or float");
    need("(", "after the function name");
    if (!take(")")) for (;;) {
      Fn::P q{Void, "", false, false, nullptr};
      q.type = parseType(&q.isConst);
      if (q.type == AUTO || q.type == Void) fail(cur(), "This parameter needs a real type");
      q.ref = take("&") && !q.isConst;
      q.name = ident("a parameter name");
      if (take("=")) q.def = expr();
      f.params.push_back(std::move(q));
      if (take(")")) break;
      need(",", "between parameters");
    }
    take("const");
    if (take(";")) return;  // forward declaration
    f.body = block();
    if (owner < 0) {
      if (fnByName.count(name)) fail(at, "There are two functions called '" + name + "'. Give one of them another name.");
      fnByName[name] = int(fns.size());
    }
    fns.push_back(std::move(f));
  }
  void topLevel() {
    if (take(";")) return;
    if (take("using")) { while (!is(";") && cur().t != END) p++; need(";", "after using"); return; }
    if (is("class")) fail(cur(), "Use 'struct' instead of 'class'");
    if (is("template") || is("namespace")) fail(cur(), "'" + cur().s + "' isn't supported in Zino scripts");
    if (take("enum")) {
      bool scoped = take("class") || take("struct");
      std::string en;
      if (cur().t == ID) { en = ident("a name"); typeNames[en] = Int; }
      need("{", "to open the enum");
      int v = 0;
      while (!take("}")) {
        Token a = cur();
        std::string n = ident("a name");
        if (take("=")) { bool neg = take("-"); if (cur().t != NUM_I) fail(cur(), "Enum values must be whole numbers"); v = int(cur().n) * (neg ? -1 : 1); p++; }
        if (!scoped) enums[n] = v;
        if (!en.empty()) enums[en + "::" + n] = v;
        v++;
        if (!is("}")) need(",", "between the names");
      }
      need(";", "after the enum");
      return;
    }
    if (take("struct")) {
      Token a = cur();
      std::string n = ident("a struct name");
      if (typeNames.count(n)) fail(a, "The name '" + n + "' is already used");
      int si = int(structs.size());
      pr.types.push_back({Struct, si, n});
      typeNames[n] = Type(pr.types.size() - 1);
      structs.push_back({n, {}});
      if (is(":")) fail(cur(), "Structs can't inherit from others in Zino scripts");
      need("{", "to open the struct");
      while (!take("}")) {
        if (cur().t == END) fail(a, "This struct is missing its closing '}'");
        if (is("public") || is("private")) { p++; need(":", ""); continue; }
        size_t save = p;
        Type ty = parseType();
        Token na = cur();
        std::string m = ident("a name");
        if (is("(")) { function(ty, m, na, si); take(";"); continue; }
        p = save;
        if (ty == typeNames[n]) fail(na, "A struct can't contain itself");
        varList(structs[si].fields);
        need(";", "after the variable");
      }
      need(";", "after the struct's '}'");
      return;
    }
    if (cur().t == PUNCT && cur().s == "}") fail(cur(), "There is one '}' too many");
    if (cur().t == ID && !atType()) {
      if (peek().s == "(" ) fail(cur(), "Instructions must be inside a function, for example: void start() { ... }");
      if (peek().t == ID) fail(cur(), "Unknown type '" + cur().s + "'");
    }
    size_t save = p;
    Type ty = parseType();
    Token na = cur();
    std::string n = ident("a name");
    if (is("(")) { function(ty, n, na, -1); return; }
    p = save;
    std::vector<Var> vs;
    varList(vs);
    need(";", "after the variable");
    for (auto& v : vs) {
      if (globalByName.count(v.name)) fail(v.at, "The variable '" + v.name + "' already exists");
      globalByName[v.name] = int(globals.size());
      globals.push_back(std::move(v));
    }
  }

  // ================================================================ code generation
  struct Local { std::string name; Type type; int slot; bool isConst; };
  std::vector<Local> locals;
  std::vector<size_t> scopes;
  int nextSlot = 0, maxSlot = 0, line = 0, curOwner = -1;
  Fn* curFn = nullptr;
  std::vector<std::vector<int>> breaks, conts;

  int emit(Op op, int c = 0, int a = 0, int b = 0) { pr.code.push_back({uint8_t(op), uint8_t(a), int16_t(b), c}); pr.lines.push_back(line); return int(pr.code.size() - 1); }
  int here() const { return int(pr.code.size()); }
  void patch(int at) { pr.code[at].c = here(); }
  int strId(const std::string& s) {
    for (size_t i = 0; i < pr.strings.size(); i++) if (pr.strings[i] == s) return int(i);
    pr.strings.push_back(s);
    return int(pr.strings.size() - 1);
  }
  void pushF(float f) { int32_t b; memcpy(&b, &f, 4); emit(PUSHF, b); }
  int newLocal(const std::string& n, Type ty, bool c = false) {
    locals.push_back({n, ty, nextSlot, c});
    int s = nextSlot++;
    maxSlot = std::max(maxSlot, nextSlot);
    return s;
  }
  void openScope() { scopes.push_back(locals.size()); }
  void closeScope() { locals.resize(scopes.back()); scopes.pop_back(); nextSlot = locals.empty() ? 0 : locals.back().slot + 1; }
  Local* findLocal(const std::string& n) { for (size_t i = locals.size(); i-- > 0;) if (locals[i].name == n) return &locals[i]; return nullptr; }

  void pushDefault(Type ty) {
    switch (kind(ty)) {
      case String: emit(PUSHS, strId("")); break;
      case List: emit(PUSHLIST); break;
      case Struct: {
        auto& f = structs[pr.types[ty].elem].fields;
        for (auto& v : f) { if (v.init) initVar(v.type, *v.init, v.at, v.byParen); else pushDefault(v.type); }
        emit(MKLIST, int(f.size()));
        break;
      }
      default: emit(PUSHNIL);
    }
  }
  static bool numeric(Kind k) { return k == Int || k == Float || k == Bool; }
  bool convertible(Type from, Type to) const { return from == to || (numeric(kind(from)) && numeric(kind(to))); }
  void convert(Type from, Type to, const Token& at, const char* what = "") {
    if (from == to) return;
    Kind a = kind(from), b = kind(to);
    if (numeric(a) && numeric(b)) {
      if (b == Float) { if (a != Float) emit(I2F); }
      else if (b == Int) { if (a == Float) emit(F2I); }
      else emit(a == Float ? F2B : I2B);
      return;
    }
    std::string hint;
    if (b == String && numeric(a)) hint = ". Use str(...) to turn a number into text";
    if (numeric(b) && a == String) hint = ". Use toNumber(...) to read a number from text";
    if (from == Void) fail(at, "This function doesn't give back a value" + std::string(what));
    fail(at, "Expected " + tname(to) + " but this is " + tname(from) + hint);
  }
  void condition(Expr& e) {
    Type ty = gen(e);
    if (kind(ty) == Object) { emit(I2B); return; }
    if (!numeric(kind(ty))) fail(e.at, "A condition must be true or false, but this is " + tname(ty));
    convert(ty, Bool, e.at);
  }
  // `Type name = init` / `Type name{...}`
  void initVar(Type ty, Expr& e, const Token& at, bool paren = false) {
    if (e.k == Expr::InitList) {
      Kind k = kind(ty);
      if (paren && k == List) {  // vector<int> v(10, 0)
        if (e.c.empty() || e.c.size() > 2) fail(at, "Use vector<...> name(count, value)");
        emit(PUSHLIST);
        convert(gen(*e.c[0]), Int, e.c[0]->at);
        if (e.c.size() == 2) convert(gen(*e.c[1]), pr.types[ty].elem, e.c[1]->at); else pushDefault(pr.types[ty].elem);
        emit(LRESIZE);
        return;
      }
      if (k == List) {
        for (auto& c : e.c) initVar(pr.types[ty].elem, *c, c->at);
        emit(MKLIST, int(e.c.size()));
        return;
      }
      if (k == Struct) {
        auto& f = structs[pr.types[ty].elem].fields;
        if (e.c.size() > f.size()) fail(at, tname(ty) + " only has " + std::to_string(f.size()) + " values");
        for (size_t i = 0; i < f.size(); i++) {
          if (i < e.c.size()) initVar(f[i].type, *e.c[i], e.c[i]->at);
          else if (f[i].init) initVar(f[i].type, *f[i].init, f[i].at, f[i].byParen);
          else pushDefault(f[i].type);
        }
        emit(MKLIST, int(f.size()));
        return;
      }
      if (k == Vec) { makeVec(e.c, at); return; }
      if (e.c.empty()) { pushDefault(ty); return; }
      if (e.c.size() != 1) fail(at, "A " + tname(ty) + " holds a single value");
      initVar(ty, *e.c[0], at);
      return;
    }
    convert(gen(e), ty, e.at);
  }
  void makeVec(std::vector<E>& c, const Token& at) {
    if (c.empty()) { emit(PUSHNIL); return; }
    if (c.size() == 1) { Type a = gen(*c[0]); if (a == Vec) return; convert(a, Float, c[0]->at); emit(MKVEC, 1); return; }
    if (c.size() != 3) fail(at, "vec3 needs three numbers: vec3(x, y, z)");
    for (auto& x : c) convert(gen(*x), Float, x->at);
    emit(MKVEC, 3);
  }

  // ---- places that can be assigned to: variable, then .field / [index] / .x
  struct Place { bool global = false; int slot = 0; struct Step { int kind; int n; Expr* idx; }; std::vector<Step> path; int comp = -1; Type type = Void; int indices = 0; };
  static bool pure(const Expr& e) {
    if (e.k == Expr::Assign || e.k == Expr::Post || e.k == Expr::Call || e.k == Expr::Method || (e.k == Expr::Un && (e.s == "++" || e.s == "--"))) return false;
    for (auto& c : e.c) if (!pure(*c)) return false;
    return true;
  }
  bool place(Expr& e, Place& o, bool write, bool quiet = false) {
    if (e.k == Expr::Name) {
      if (Local* l = findLocal(e.s)) {
        if (write && l->isConst) { if (quiet) return false; fail(e.at, "'" + e.s + "' is const, so it can't be changed"); }
        o.slot = l->slot; o.type = l->type;
        return true;
      }
      if (curOwner >= 0) {  // field of the struct this method belongs to; `this` is local slot 0
        auto& f = structs[curOwner].fields;
        for (size_t i = 0; i < f.size(); i++) if (f[i].name == e.s) { o.slot = 0; o.path.push_back({0, int(i), nullptr}); o.type = f[i].type; return true; }
      }
      auto g = globalByName.find(e.s);
      if (g != globalByName.end()) {
        if (write && globals[g->second].isConst) { if (quiet) return false; fail(e.at, "'" + e.s + "' is const, so it can't be changed"); }
        o.global = true; o.slot = g->second; o.type = pr.globalTypes[g->second];
        return true;
      }
      if (quiet) return false;
      if (enums.count(e.s)) fail(e.at, "'" + e.s + "' is a constant and can't be changed");
      unknown(e.at, e.s);
    }
    if (e.k == Expr::Member) {
      if (!place(*e.c[0], o, write, quiet)) return false;
      if (o.comp >= 0) { if (quiet) return false; fail(e.at, "A number has no part called '" + e.s + "'"); }
      if (kind(o.type) == Vec) {
        int c = e.s == "x" ? 0 : e.s == "y" ? 1 : e.s == "z" ? 2 : -1;
        if (c < 0) { if (quiet) return false; fail(e.at, "A vec3 has x, y and z, not '" + e.s + "'"); }
        o.comp = c; o.type = Float;
        return true;
      }
      if (kind(o.type) == Struct) {
        auto& f = structs[pr.types[o.type].elem].fields;
        for (size_t i = 0; i < f.size(); i++) if (f[i].name == e.s) { o.path.push_back({0, int(i), nullptr}); o.type = f[i].type; return true; }
        if (quiet) return false;
        fail(e.at, tname(o.type) + " has no part called '" + e.s + "'");
      }
      return false;
    }
    if (e.k == Expr::Index) {
      if (!place(*e.c[0], o, write, quiet)) return false;
      if (kind(o.type) != List) return false;
      o.path.push_back({1, 0, e.c[1].get()});
      o.indices++;
      o.type = pr.types[o.type].elem;
      return true;
    }
    return false;
  }
  void placeIndices(Place& o) { for (auto& s : o.path) if (s.kind == 1) convert(gen(*s.idx), Int, s.idx->at); }
  // Points the VM's reference register at the place. `above`: values on the stack above the indices.
  void refTo(Place& o, int above) {
    emit(o.global ? REFG : REFL, o.slot);
    int k = 0;
    for (auto& s : o.path) { if (s.kind == 0) emit(REFFIELD, s.n); else emit(REFIDX, above + o.indices - 1 - k++); }
  }
  void loadPlace(Place& o, int above) { refTo(o, above); if (o.comp >= 0) emit(LOADCOMP, o.comp); else emit(LOADREF); }
  // Value on top of the stack goes into the place and stays on the stack; the indices below it are removed.
  void storePlace(Place& o) {
    if (o.path.empty() && o.comp < 0) { emit(o.global ? STOREG : STOREL, o.slot); return; }
    refTo(o, 1);
    if (o.comp >= 0) emit(STORECOMP, o.comp); else emit(STOREREF);
    if (o.indices) emit(SLIDE, o.indices);
  }
  [[noreturn]] void unknown(const Token& at, const std::string& n) {
    // suggest the closest known name
    std::string best;
    int bd = 3;
    auto dist = [](const std::string& a, const std::string& b) {
      std::vector<int> d(b.size() + 1);
      for (size_t j = 0; j <= b.size(); j++) d[j] = int(j);
      for (size_t i = 1; i <= a.size(); i++) { int prev = d[0]; d[0] = int(i); for (size_t j = 1; j <= b.size(); j++) { int c = d[j]; d[j] = std::min({d[j] + 1, d[j - 1] + 1, prev + (tolower(a[i - 1]) != tolower(b[j - 1]))}); prev = c; } }
      return d[b.size()];
    };
    auto tryName = [&](const std::string& c) { int d = dist(n, c); if (d < bd) { bd = d; best = c; } };
    for (auto& l : locals) if (!l.name.empty()) tryName(l.name);
    for (auto& g : globals) tryName(g.name);
    for (auto& f : fnByName) tryName(f.first);
    for (auto& f : api.all()) tryName(f.name);
    fail(at, "'" + n + "' doesn't exist" + (best.empty() ? "" : ". Did you mean '" + best + "'?"));
  }

  Type binaryOp(const std::string& op, Type a, Type b, const Token& at) {  // both operands are on the stack
    Kind x = kind(a), y = kind(b);
    bool cmp = op == "==" || op == "!=" || op == "<" || op == ">" || op == "<=" || op == ">=";
    if (numeric(x) && numeric(y)) {
      bool bits = op == "&" || op == "|" || op == "^" || op == "<<" || op == ">>" || op == "%";
      if (x == Float || y == Float) {
        if (bits) fail(at, op == "%" ? "% only works with whole numbers. Use mod(a, b) for floats." : "'" + op + "' only works with whole numbers");
        if (y != Float) emit(I2F);
        if (x != Float) emit(I2F, 1);  // converts the value under the top
        if (op == "+") emit(ADDF); else if (op == "-") emit(SUBF); else if (op == "*") emit(MULF); else if (op == "/") emit(DIVF);
        else if (op == "<") emit(LTF); else if (op == "<=") emit(LEF); else if (op == ">") emit(LTF, 0, 1); else if (op == ">=") emit(LEF, 0, 1);
        else if (op == "==") emit(EQF); else { emit(EQF); emit(NOT); }
        return cmp ? Bool : Float;
      }
      static const std::unordered_map<std::string, Op> m = {{"+", ADDI}, {"-", SUBI}, {"*", MULI}, {"/", DIVI}, {"%", MODI}, {"&", ANDB}, {"|", ORB}, {"^", XORB}, {"<<", SHL}, {">>", SHR}, {"<", LTI}, {"<=", LEI}, {"==", EQI}};
      if (op == ">") emit(LTI, 0, 1);
      else if (op == ">=") emit(LEI, 0, 1);
      else if (op == "!=") { emit(EQI); emit(NOT); }
      else emit(m.at(op));
      return cmp ? Bool : Int;
    }
    if (x == Vec || y == Vec) {
      if (x == Vec && y == Vec) {
        if (op == "+") emit(ADDV); else if (op == "-") emit(SUBV); else if (op == "*") emit(MULV); else if (op == "/") emit(DIVV);
        else if (op == "==") { emit(EQV); return Bool; } else if (op == "!=") { emit(EQV); emit(NOT); return Bool; }
        else fail(at, "'" + op + "' doesn't work with vec3");
        return Vec;
      }
      if (x == Vec && numeric(y) && (op == "*" || op == "/")) { convert(b, Float, at); emit(op == "*" ? SCALEV : DIVVF); return Vec; }
      if (numeric(x) && op == "*") { if (x != Float) emit(I2F, 1); emit(SCALEV, 0, 1); return Vec; }
      fail(at, "Can't use '" + op + "' between " + tname(a) + " and " + tname(b) + (numeric(x) || numeric(y) ? ". Use vec3(x, y, z)." : ""));
    }
    if (x == String && y == String) {
      if (op == "+") { emit(ADDS); return String; }
      if (op == "==") emit(EQS); else if (op == "!=") { emit(EQS); emit(NOT); } else if (op == "<") emit(LTS); else if (op == ">") emit(LTS, 0, 1);
      else fail(at, "'" + op + "' doesn't work with text");
      return Bool;
    }
    if (op == "+" && ((x == String && numeric(y)) || (y == String && numeric(x)))) {
      bool top = x == String;
      Kind n = top ? y : x;
      emit(n == Float ? F2S : n == Bool ? B2S : I2S, top ? 0 : 1);
      emit(ADDS);
      return String;
    }
    if (x == Object && y == Object && (op == "==" || op == "!=")) { emit(EQI); if (op == "!=") emit(NOT); return Bool; }
    if (x == Struct || y == Struct || x == List || y == List) fail(at, "'" + op + "' doesn't work with " + tname(x == Struct || x == List ? a : b));
    fail(at, "Can't use '" + op + "' between " + tname(a) + " and " + tname(b));
  }
  static bool rawLiteral(const Expr& e) { return e.k == Expr::Lit; }

  void toText(Type ty, const Token& at) {
    switch (kind(ty)) {
      case String: break;
      case Bool: emit(B2S); break;
      case Int: emit(I2S); break;
      case Float: emit(F2S); break;
      case Vec: emit(V2S); break;
      case Object: emit(O2S); break;
      case Void: fail(at, "This function doesn't give back a value");
      default: fail(at, "A " + tname(ty) + " can't be shown as text directly");
    }
  }

  Type typeOf(Expr& e) {  // type of an expression without keeping its code
    if (e.known >= 0) return e.known;
    size_t mark = pr.code.size();
    e.known = gen(e);
    pr.code.resize(mark);
    pr.lines.resize(mark);
    return e.known;
  }
  Type gen(Expr& e) {
    line = e.at.line;
    switch (e.k) {
      case Expr::Num: emit(PUSHI, int32_t(e.n)); return Int;
      case Expr::Flt: pushF(float(e.n)); return Float;
      case Expr::Boo: emit(PUSHI, int(e.n)); return Bool;
      case Expr::Lit: emit(PUSHS, strId(e.s)); return String;
      case Expr::Null: emit(PUSHNIL); return Object;
      case Expr::Name: {
        if (e.s == "cout") return STREAM_T;
        if (e.s == "endl") fail(e.at, "endl only works after cout <<");
        Place o;
        if (place(e, o, false, true)) {
          if (o.path.empty()) emit(o.global ? LOADG : LOADL, o.slot); else loadPlace(o, 0);
          return o.type;
        }
        auto en = enums.find(e.s);
        if (en != enums.end()) { emit(PUSHI, en->second); return Int; }
        if (e.s == "self") { emit(CALLAPI, (*api.find("self"))[0], 0); return Object; }
        if (e.s == "PI" || e.s == "M_PI") { pushF(PI); return Float; }
        if (fnByName.count(e.s) || api.find(e.s)) fail(e.at, "'" + e.s + "' is a function. Add ( ) to call it.");
        unknown(e.at, e.s);
      }
      case Expr::Member: {
        Type ty = gen(*e.c[0]);
        line = e.at.line;
        if (kind(ty) == Vec) {
          int c = e.s == "x" ? 0 : e.s == "y" ? 1 : e.s == "z" ? 2 : -1;
          if (c < 0) fail(e.at, "A vec3 has x, y and z, not '" + e.s + "'");
          emit(COMP, c);
          return Float;
        }
        if (kind(ty) == Struct) {
          auto& f = structs[pr.types[ty].elem].fields;
          for (size_t i = 0; i < f.size(); i++) if (f[i].name == e.s) { emit(FIELD, int(i)); return f[i].type; }
        }
        if (kind(ty) == Object || kind(ty) == List || kind(ty) == String) fail(e.at, "Add ( ) to call " + e.s + "()");
        fail(e.at, tname(ty) + " has no part called '" + e.s + "'");
      }
      case Expr::Index: {
        Type ty = gen(*e.c[0]);
        if (kind(ty) == String) fail(e.at, "Use substr(position, 1) to get one letter of a text");
        if (kind(ty) != List) fail(e.at, "[ ] only works on a vector, but this is " + tname(ty));
        convert(gen(*e.c[1]), Int, e.c[1]->at);
        line = e.at.line;
        emit(INDEX);
        return pr.types[ty].elem;
      }
      case Expr::Un: {
        if (e.s == "++" || e.s == "--") return increment(e, true);
        if (e.s == "!") { condition(*e.c[0]); emit(NOT); return Bool; }
        Type ty = gen(*e.c[0]);
        if (e.s == "~") { convert(ty, Int, e.at); emit(NOTB); return Int; }
        if (kind(ty) == Vec) { if (e.s == "-") emit(NEGV); return Vec; }
        if (!numeric(kind(ty))) fail(e.at, "'" + e.s + "' only works with numbers");
        if (e.s == "-") emit(ty == Float ? NEGF : NEGI);
        return ty == Float ? Float : Int;
      }
      case Expr::Post: return increment(e, false);
      case Expr::Bin: {
        if (e.s == "&&" || e.s == "||") {
          condition(*e.c[0]);
          int j = emit(e.s == "&&" ? JFK : JTK);
          emit(POP);
          condition(*e.c[1]);
          patch(j);
          return Bool;
        }
        if (e.s == "+" && (rawLiteral(*e.c[0]) || rawLiteral(*e.c[1]))) {
          // real C++ treats "text" + 5 as pointer arithmetic; explain instead of misbehaving
          bool l = rawLiteral(*e.c[0]), r = rawLiteral(*e.c[1]);
          if (l && r) fail(e.at, "C++ can't add two quoted texts. Write them as one, or use string(\"...\") + \"...\"");
          if (numeric(kind(typeOf(l ? *e.c[1] : *e.c[0])))) fail(e.at, "C++ can't add a number to quoted text. Use str(...), like \"Score: \" + str(score)");
        }
        Type a = gen(*e.c[0]);
        if (kind(a) == Stream) {
          if (e.s != "<<") fail(e.at, "Use << to print with cout");
          if (e.c[1]->k == Expr::Name && e.c[1]->s == "endl") { emit(ENDL); return a; }
          toText(gen(*e.c[1]), e.c[1]->at);
          emit(PRINT);
          return a;
        }
        Type b = gen(*e.c[1]);
        line = e.at.line;
        if (a == Void || b == Void) fail(e.at, "This function doesn't give back a value");
        return binaryOp(e.s, a, b, e.at);
      }
      case Expr::Assign: {
        Place o;
        if (!place(*e.c[0], o, true)) fail(e.at, "Only variables can be changed with '='" + std::string(e.c[0]->k == Expr::Method || e.c[0]->k == Expr::Member ? ". To change an object use its functions, like setPosition(...)" : ""));
        placeIndices(o);
        if (e.s.empty()) initVar(o.type, *e.c[1], e.at);
        else {
          if (o.path.empty() && o.comp < 0) emit(o.global ? LOADG : LOADL, o.slot); else loadPlace(o, 0);
          Type r = binaryOp(e.s, o.type, gen(*e.c[1]), e.at);
          convert(r, o.type, e.at);
        }
        line = e.at.line;
        storePlace(o);
        return o.type;
      }
      case Expr::Cond: {
        condition(*e.c[0]);
        int j = emit(JF);
        Type a = gen(*e.c[1]);
        int fix = emit(NOP), k = emit(JMP);
        patch(j);
        Type b = gen(*e.c[2]);
        if (a != b) {
          if (!numeric(kind(a)) || !numeric(kind(b))) fail(e.at, "Both results of ?: must have the same type");
          Type r = a == Float || b == Float ? Float : Int;
          if (r == Float && a != Float) pr.code[fix].op = I2F;
          convert(b, r, e.at);
          a = r;
        }
        patch(k);
        return a;
      }
      case Expr::Cast: case Expr::Ctor: return construct(e);
      case Expr::InitList: fail(e.at, "I can't tell what type { ... } should be here. Write the type first, like vec3{1, 2, 3}");
      case Expr::Call: return call(e);
      case Expr::Method: return method(e);
    }
    return Void;
  }
  Type construct(Expr& e) {
    Type ty = e.type;
    Kind k = kind(ty);
    if (k == Vec) { makeVec(e.c, e.at); return Vec; }
    if (k == List || k == Struct) {
      Expr l;
      l.k = Expr::InitList;
      l.at = e.at;
      l.c = std::move(e.c);
      if (k == Struct && e.s != "{" && !l.c.empty()) fail(e.at, "Create it with braces: " + tname(ty) + "{...}");
      if (l.c.empty()) pushDefault(ty); else initVar(ty, l, e.at, e.s != "{");
      e.c = std::move(l.c);
      return ty;
    }
    if (e.c.empty()) { pushDefault(ty); return ty; }
    if (e.c.size() != 1) fail(e.at, tname(ty) + "(...) takes one value");
    Type a = gen(*e.c[0]);
    if (k == String) { if (a != String) fail(e.at, "Use str(...) to turn this into text"); return ty; }
    if (k == Void) fail(e.at, "Can't convert to void");
    convert(a, ty, e.at);
    return ty;
  }
  Type increment(Expr& e, bool prefix) {
    Place o;
    if (!place(*e.c[0], o, true)) fail(e.at, "'" + e.s + "' only works on a variable");
    if (o.type != Int && o.type != Float) fail(e.at, "'" + e.s + "' only works on numbers");
    placeIndices(o);
    if (o.path.empty() && o.comp < 0) emit(o.global ? LOADG : LOADL, o.slot); else loadPlace(o, 0);
    bool fl = o.type == Float, up = e.s == "++";
    if (fl) { pushF(1); emit(up ? ADDF : SUBF); } else { emit(PUSHI, 1); emit(up ? ADDI : SUBI); }
    storePlace(o);
    if (!prefix) { if (fl) { pushF(1); emit(up ? SUBF : ADDF); } else { emit(PUSHI, 1); emit(up ? SUBI : ADDI); } }
    return o.type;
  }
  void checkCount(const Token& at, const std::string& n, size_t got, size_t min, size_t max) {
    if (got >= min && got <= max) return;
    std::string want = min == max ? std::to_string(min) : std::to_string(min) + " to " + std::to_string(max);
    fail(at, n + "() needs " + (max == 0 ? "no values" : want + (max == 1 && min == 1 ? " value" : " values")) + ", but got " + std::to_string(got));
  }
  Type callUser(int fi, std::vector<E>& a, size_t first, const Token& at, Place* self, Type selfType) {
    Fn& f = fns[fi];
    size_t min = 0;
    for (auto& q : f.params) if (!q.def) min++;
    checkCount(at, f.name, a.size() - first, min, f.params.size());
    if (self) { if (self->path.empty() && self->comp < 0) emit(self->global ? LOADG : LOADL, self->slot); else { placeIndices(*self); loadPlace(*self, 0); if (self->indices) emit(SLIDE, self->indices); } }
    std::vector<Place> outs;
    for (size_t i = 0; i < f.params.size(); i++) {
      auto& q = f.params[i];
      if (first + i < a.size()) {
        Expr& x = *a[first + i];
        if (q.ref) {
          Place o;
          if (!place(x, o, true)) fail(x.at, "'" + q.name + "' is a reference (&), so it needs a variable here");
          if (o.type != q.type) fail(x.at, "Expected a " + tname(q.type) + " variable but this is " + tname(o.type));
          for (auto& s : o.path) if (s.kind == 1 && !pure(*s.idx)) fail(x.at, "Store the index in a variable first");
          gen(x);
          outs.push_back(o);
        } else initVar(q.type, x, x.at);
      } else initVar(q.type, *q.def, at);
    }
    line = at.line;
    emit(CALL, f.index);
    // copy reference parameters back into the caller's variables
    int k = 0;
    auto writeBack = [&](Place& o) {
      placeIndices(o);
      emit(REFOUT, k++);
      storePlace(o);
      emit(POP);
    };
    if (f.owner >= 0) { if (self) writeBack(*self); else k++; }
    for (auto& o : outs) writeBack(o);
    (void)selfType;
    return f.ret;
  }
  Type callApi(const std::vector<int>& cands, std::vector<E>& a, size_t first, const Token& at, bool viaMethod) {
    // pick the overload whose parameters fit best
    int best = -1, bestCost = 1000;
    std::vector<Type> types;
    std::string name = api.all()[cands[0]].name;
    for (size_t i = first; i < a.size(); i++) types.push_back(a[i]->k == Expr::InitList ? Type(Vec) : typeOf(*a[i]));
    for (int id : cands) {
      const ApiFn& f = api.all()[id];
      if (viaMethod && !f.method) continue;
      size_t off = f.method ? 1 : 0, n = f.params.size() - off, min = 0;
      if (f.variadic) { best = id; break; }
      for (size_t i = 0; i < n; i++) if (f.params[off + i].def.empty()) min++;
      if (types.size() < min || types.size() > n) continue;
      int cost = 0;
      for (size_t i = 0; i < types.size(); i++) {
        Type w = f.params[off + i].type;
        if (types[i] == w) continue;
        if (kind(w) == Any) { cost += 1; continue; }
        cost += convertible(types[i], w) ? (w == Float ? 1 : 2) : 100;
      }
      if (cost < bestCost) { bestCost = cost; best = id; }
    }
    if (best < 0) {
      const ApiFn& f = api.all()[cands[0]];
      if (viaMethod && !f.method) fail(at, "Call " + name + "(...) on its own, without the 'something.' in front");
      size_t off = f.method ? 1 : 0, min = 0;
      for (size_t i = off; i < f.params.size(); i++) if (f.params[i].def.empty()) min++;
      if (cands.size() > 1) fail(at, name + "() doesn't take " + std::to_string(types.size()) + " values. Use: " + f.decl);
      checkCount(at, name, types.size(), min, f.params.size() - off);
    }
    const ApiFn& f = api.all()[best];
    size_t off = f.method ? 1 : 0;
    if (f.method && !viaMethod) emit(CALLAPI, (*api.find("self"))[0], 0);
    int n = int(off);
    for (size_t i = first; i < a.size(); i++, n++) {
      if (f.variadic) { toText(gen(*a[i]), a[i]->at); continue; }
      Type w = f.params[off + i - first].type;
      if (kind(w) == Any) toText(gen(*a[i]), a[i]->at);
      else if (a[i]->k == Expr::InitList) initVar(w, *a[i], a[i]->at);
      else convert(gen(*a[i]), w, a[i]->at);
    }
    for (; !f.variadic && size_t(n) < f.params.size(); n++) {
      const Param& q = f.params[n];
      if (q.type == Float) pushF(strtof(q.def.c_str(), nullptr));
      else if (q.type == String) emit(PUSHS, strId(q.def.substr(1, q.def.size() - 2)));
      else emit(PUSHI, q.def == "true" ? 1 : atoi(q.def.c_str()));
    }
    line = at.line;
    emit(CALLAPI, best, 0, n);
    return f.ret;
  }
  Type call(Expr& e) {
    if (curOwner >= 0) for (size_t i = 0; i < fns.size(); i++) if (fns[i].owner == curOwner && fns[i].name == e.s) { Place me; me.type = Void; return callUser(int(i), e.c, 0, e.at, &me, Void); }
    auto f = fnByName.find(e.s);
    if (f != fnByName.end()) return callUser(f->second, e.c, 0, e.at, nullptr, Void);
    if (findLocal(e.s) || globalByName.count(e.s)) fail(e.at, "'" + e.s + "' is a variable, not a function");
    if (auto* a = api.find(e.s)) return callApi(*a, e.c, 0, e.at, false);
    unknown(e.at, e.s);
  }
  Type method(Expr& e) {
    Place o;
    size_t mark = pr.code.size();
    Type ty = gen(*e.c[0]);
    size_t n = e.c.size() - 1;
    auto want = [&](size_t a, size_t b) { checkCount(e.at, e.s, n, a, b); };
    Kind k = kind(ty);
    line = e.at.line;
    if (k == Object) {
      auto* a = api.find(e.s);
      if (!a) fail(e.at, "Object has no function called '" + e.s + "'");
      return callApi(*a, e.c, 1, e.at, true);
    }
    if (k == String) {
      if (e.s == "size" || e.s == "length") { want(0, 0); emit(SSIZE); return Int; }
      if (e.s == "empty") { want(0, 0); emit(SSIZE); emit(I2B); emit(NOT); return Bool; }
      if (e.s == "substr") {
        want(1, 2);
        convert(gen(*e.c[1]), Int, e.at);
        if (n == 2) convert(gen(*e.c[2]), Int, e.at); else emit(PUSHI, 0x7fffffff);
        emit(SSUB);
        return String;
      }
      if (e.s == "contains") { want(1, 1); convert(gen(*e.c[1]), String, e.at); emit(SHAS); return Bool; }
      if (e.s == "upper" || e.s == "lower") { want(0, 0); emit(e.s == "upper" ? SUPPER : SLOWER); return String; }
      fail(e.at, "Text has no function called '" + e.s + "'. Try size(), empty(), substr(), contains(), upper() or lower()");
    }
    if (k == List) {
      Type el = pr.types[ty].elem;
      if (e.s == "size") { want(0, 0); emit(LSIZE); return Int; }
      if (e.s == "empty") { want(0, 0); emit(LSIZE); emit(I2B); emit(NOT); return Bool; }
      if (e.s == "back" || e.s == "front") { want(0, 0); emit(e.s == "back" ? LBACK : LFRONT); return el; }
      if (e.s == "indexOf" || e.s == "contains") {
        want(1, 1);
        convert(gen(*e.c[1]), el, e.at);
        if (el > Object) fail(e.at, "indexOf() doesn't work for a vector of " + tname(el));
        emit(LINDEXOF, el);
        if (e.s == "contains") { emit(PUSHI, -1); emit(EQI); emit(NOT); return Bool; }
        return Int;
      }
      // everything else changes the vector, so work on the original
      pr.code.resize(mark);
      pr.lines.resize(mark);
      if (!place(*e.c[0], o, true)) fail(e.at, "'" + e.s + "' needs a vector variable");
      placeIndices(o);
      int above = 0;
      Op op;
      if (e.s == "push_back" || e.s == "emplace_back") { want(1, 1); initVar(el, *e.c[1], e.at); op = LPUSH; above = 1; }
      else if (e.s == "pop_back") { want(0, 0); op = LPOP; }
      else if (e.s == "clear") { want(0, 0); op = LCLEAR; }
      else if (e.s == "removeAt") { want(1, 1); convert(gen(*e.c[1]), Int, e.at); op = LREMOVE; above = 1; }
      else if (e.s == "insertAt") { want(2, 2); convert(gen(*e.c[1]), Int, e.at); initVar(el, *e.c[2], e.at); op = LINSERT; above = 2; }
      else if (e.s == "shuffle") { want(0, 0); op = LSHUFFLE; }
      else if (e.s == "sort") { want(0, 0); if (el != Int && el != Float && el != String) fail(e.at, "sort() works for numbers and text"); op = LSORT; }
      else fail(e.at, "vector has no function called '" + e.s + "'. Try push_back, pop_back, size, clear, removeAt, insertAt, indexOf, contains, sort or shuffle");
      line = e.at.line;
      refTo(o, above);
      emit(op, el);
      for (int i = 0; i < o.indices + above; i++) emit(POP);
      return Void;
    }
    if (k == Struct) {
      int si = pr.types[ty].elem;
      for (size_t i = 0; i < fns.size(); i++) if (fns[i].owner == si && fns[i].name == e.s) {
        pr.code.resize(mark);
        pr.lines.resize(mark);
        if (place(*e.c[0], o, false, true)) return callUser(int(i), e.c, 1, e.at, &o, ty);
        int slot = newLocal("", ty);  // temporary: call on a copy
        gen(*e.c[0]);
        emit(STOREL, slot);
        emit(POP);
        o = Place();
        o.slot = slot;
        o.type = ty;
        return callUser(int(i), e.c, 1, e.at, &o, ty);
      }
      fail(e.at, tname(ty) + " has no function called '" + e.s + "'");
    }
    fail(e.at, tname(ty) + " has no functions");
  }

  // ---- statements
  void declare(Var& v) {
    line = v.at.line;
    if (scopes.size()) for (size_t i = scopes.back(); i < locals.size(); i++) if (locals[i].name == v.name) fail(v.at, "The variable '" + v.name + "' already exists here");
    Type ty = v.type;
    if (ty == AUTO) {
      if (v.init->k == Expr::InitList) fail(v.at, "'auto' can't guess the type of { ... }. Write the type.");
      ty = gen(*v.init);
      if (ty == Void) fail(v.at, "This function doesn't give back a value");
    } else if (v.init) initVar(ty, *v.init, v.at, v.byParen);
    else pushDefault(ty);
    int s = newLocal(v.name, ty, v.isConst);
    emit(STOREL, s);
    emit(POP);
  }
  void loopEnd(int contTarget) {
    for (int j : breaks.back()) patch(j);
    for (int j : conts.back()) pr.code[j].c = contTarget;
    breaks.pop_back();
    conts.pop_back();
  }
  void genStmt(Stmt& s) {
    line = s.at.line;
    switch (s.k) {
      case Stmt::Empty: break;
      case Stmt::Block: openScope(); for (auto& c : s.body) genStmt(*c); closeScope(); break;
      case Stmt::Exp: {
        Type ty = gen(*s.a);
        auto k = s.a->k;
        if (k == Expr::Bin && kind(ty) != Stream) fail(s.a->at, s.a->s == "==" ? "This only compares. Use a single = to change a variable." : "The result of this calculation isn't used");
        if (k == Expr::Name) fail(s.a->at, "This line doesn't do anything");
        if (ty != Void && kind(ty) != Stream) emit(POP);
        break;
      }
      case Stmt::Decl: for (auto& v : s.vars) declare(v); break;
      case Stmt::If: {
        condition(*s.a);
        int j = emit(JF);
        openScope(); genStmt(*s.body[0]); closeScope();
        if (s.body.size() > 1) {
          int k = emit(JMP);
          patch(j);
          openScope(); genStmt(*s.body[1]); closeScope();
          patch(k);
        } else patch(j);
        break;
      }
      case Stmt::While: {
        int top = here();
        condition(*s.a);
        int j = emit(JF);
        breaks.emplace_back(); conts.emplace_back();
        openScope(); genStmt(*s.body[0]); closeScope();
        line = s.at.line;
        emit(JMP, top);
        patch(j);
        loopEnd(top);
        break;
      }
      case Stmt::DoWhile: {
        int top = here();
        breaks.emplace_back(); conts.emplace_back();
        openScope(); genStmt(*s.body[0]); closeScope();
        int c = here();
        condition(*s.a);
        emit(JT, top);
        loopEnd(c);
        break;
      }
      case Stmt::For: {
        openScope();
        for (auto& v : s.vars) declare(v);
        genStmt(*s.body[0]);
        int top = here(), j = -1;
        if (s.a) { condition(*s.a); j = emit(JF); }
        breaks.emplace_back(); conts.emplace_back();
        openScope(); genStmt(*s.body[1]); closeScope();
        int c = here();
        line = s.at.line;
        if (s.b) { Type ty = gen(*s.b); if (ty != Void) emit(POP); }
        emit(JMP, top);
        if (j >= 0) patch(j);
        loopEnd(c);
        closeScope();
        break;
      }
      case Stmt::Range: {
        openScope();
        bool write = s.ref && !s.isConst;
        Place o;
        Type lt;
        int lst = -1;
        if (write) {
          if (!place(*s.a, o, true) || o.indices) fail(s.a->at, "for (... & ...) needs a vector variable");
          lt = o.type;
        } else {
          if (s.a->k == Expr::InitList && s.vars[0].type != AUTO) {  // for (string s : {"a", "b"})
            lt = listOf(s.vars[0].type);
            initVar(lt, *s.a, s.a->at);
          } else lt = gen(*s.a);
          lst = newLocal("", lt);
          emit(STOREL, lst);
          emit(POP);
        }
        if (kind(lt) != List) fail(s.a->at, "for (... : ...) needs a vector, but this is " + tname(lt));
        auto loadList = [&] { if (write) { if (o.path.empty()) emit(o.global ? LOADG : LOADL, o.slot); else loadPlace(o, 0); } else emit(LOADL, lst); };
        Type el = pr.types[lt].elem, vt = s.vars[0].type == AUTO ? el : s.vars[0].type;
        if (write && vt != el) fail(s.vars[0].at, "The variable must be a " + tname(el) + "&");
        int idx = newLocal("", Int);
        emit(PUSHI, 0); emit(STOREL, idx); emit(POP);
        int var = newLocal(s.vars[0].name, vt, s.isConst);
        int top = here();
        emit(LOADL, idx); loadList(); emit(LSIZE); emit(LTI);
        int j = emit(JF);
        loadList(); emit(LOADL, idx); emit(INDEX);
        convert(el, vt, s.at);
        emit(STOREL, var); emit(POP);
        breaks.emplace_back(); conts.emplace_back();
        openScope(); genStmt(*s.body[0]); closeScope();
        int c = here();
        auto back = [&] { emit(LOADL, idx); emit(LOADL, var); emit(o.global ? REFG : REFL, o.slot); for (auto& q : o.path) emit(REFFIELD, q.n); emit(REFIDX, 1); emit(STOREREF); emit(POP); emit(POP); };
        if (write) back();
        emit(LOADL, idx); emit(PUSHI, 1); emit(ADDI); emit(STOREL, idx); emit(POP);
        emit(JMP, top);
        if (write && !breaks.back().empty()) { for (int b : breaks.back()) patch(b); breaks.back().clear(); back(); }
        patch(j);
        loopEnd(c);
        closeScope();
        break;
      }
      case Stmt::Switch: {
        openScope();
        Type ty = gen(*s.a);
        if (kind(ty) == Bool) ty = Int;
        if (kind(ty) != Int) fail(s.a->at, "switch works with whole numbers and enums. Use if/else for " + tname(ty));
        int v = newLocal("", ty);
        emit(STOREL, v); emit(POP);
        std::vector<std::pair<Stmt*, int>> jumps;
        for (auto& c : s.body) if (c->k == Stmt::Case && c->a) { emit(LOADL, v); convert(gen(*c->a), Int, c->at); emit(EQI); jumps.push_back({c.get(), emit(JT)}); }
        int def = emit(JMP);
        bool hasDef = false;
        breaks.emplace_back();
        for (auto& c : s.body) {
          if (c->k == Stmt::Case) { if (!c->a) { patch(def); hasDef = true; } for (auto& q : jumps) if (q.first == c.get()) patch(q.second); }
          else genStmt(*c);
        }
        if (!hasDef) patch(def);
        for (int b : breaks.back()) patch(b);
        breaks.pop_back();
        closeScope();
        break;
      }
      case Stmt::Case: fail(s.at, "'case' only works inside a switch");
      case Stmt::Break: if (breaks.empty()) fail(s.at, "'break' only works inside a loop"); breaks.back().push_back(emit(JMP)); break;
      case Stmt::Continue: if (conts.empty()) fail(s.at, "'continue' only works inside a loop"); conts.back().push_back(emit(JMP)); break;
      case Stmt::Return:
        if (curFn->ret == Void) { if (s.a) fail(s.at, "This is a void function, so it can't return a value"); emit(RET, 0); }
        else {
          if (!s.a) fail(s.at, "This function must return a " + tname(curFn->ret));
          initVar(curFn->ret, *s.a, s.a->at);
          emit(RET, 1);
        }
        break;
    }
  }
  static bool returns(const Stmt& s) {
    if (s.k == Stmt::Return) return true;
    if (s.k == Stmt::Block) { for (auto& c : s.body) if (returns(*c)) return true; }
    if (s.k == Stmt::If) return s.body.size() > 1 && returns(*s.body[0]) && returns(*s.body[1]);
    if (s.k == Stmt::While && s.a->k == Expr::Boo && s.a->n) return true;
    if (s.k == Stmt::Switch || s.k == Stmt::DoWhile) { for (auto& c : s.body) if (returns(*c)) return true; }
    return false;
  }
  template <class F> void guarded(F f) {
    try { f(); } catch (Err& e) {
      errors.push_back({e.line, e.col, e.msg});
      locals.clear(); scopes.clear(); breaks.clear(); conts.clear();
      nextSlot = 0;
    }
  }
  void resync() {  // after a syntax error skip to the next plausible top-level item
    int d = 0;
    while (cur().t != END) {
      if (is("{")) d++;
      if (is("}")) { d--; p++; if (d <= 0) return; continue; }
      if (is(";") && d <= 0) { p++; return; }
      p++;
    }
  }
  void run(const std::string& src) {
    try { t = lex(src); } catch (Err& e) { errors.push_back({e.line, e.col, e.msg}); return; }
    while (cur().t != END && errors.size() < 8) { size_t before = p; guarded([&] { topLevel(); }); if (!errors.empty() && errors.size() && p < t.size() && before == p) resync(); else if (!errors.empty()) resync(); }
    if (!errors.empty()) return;

    static const std::unordered_map<std::string, std::vector<Type>> events = {{"start", {}}, {"update", {Float}}, {"onCollision", {Object}}, {"onCollisionEnd", {Object}}, {"onTrigger", {Object}}, {"onTriggerEnd", {Object}}, {"onClick", {}}, {"onMessage", {String}}, {"onKey", {String}}, {"onDestroy", {}}, {"onButton", {String}}, {"onScreen", {String}}, {"onChange", {String, Float}}};
    pr.fns.resize(fns.size() + 1);
    pr.fns[0].name = "<variables>";
    for (size_t i = 0; i < fns.size(); i++) {
      Fn& f = fns[i];
      f.index = int(i + 1);
      Function& o = pr.fns[i + 1];
      o.name = f.owner >= 0 ? structs[f.owner].name + "." + f.name : f.name;
      o.ret = f.ret;
      int base = f.owner >= 0 ? 1 : 0;
      o.params = int(f.params.size()) + base;
      if (base) o.refs.push_back(0);
      for (size_t k = 0; k < f.params.size(); k++) { o.paramTypes.push_back(f.params[k].type); if (f.params[k].ref) o.refs.push_back(int(k) + base); }
      if (f.owner < 0) {
        size_t u = f.name.find('_');
        auto ev = events.find(f.name.substr(0, u));
        if (ev != events.end() && (u == std::string::npos || (u + 1 < f.name.size() && f.name.find_first_not_of("0123456789", u + 1) == std::string::npos))) {
          if (o.paramTypes != ev->second) {
            std::string sig = "void " + ev->first + "(" + (ev->second.empty() ? "" : ev->second.size() > 1 ? "string name, float value" : ev->second[0] == Float ? "float dt" : ev->second[0] == String ? "string text" : "Object other") + ")";
            guarded([&] { fail(f.at, "Write this event as: " + sig); });
          }
        }
      }
    }
    for (auto& g : globals) { pr.globalNames.push_back(g.name); pr.globalTypes.push_back(g.type); }

    auto finish = [&](Function& o, int entry) { o.entry = entry; o.locals = maxSlot; };
    // fns[0]: variables
    Fn init{};
    init.ret = Void;
    curFn = &init;
    int entry = here();
    nextSlot = maxSlot = 0;
    for (size_t i = 0; i < globals.size(); i++) guarded([&] {
      Var& v = globals[i];
      line = v.at.line;
      if (v.type == AUTO) fail(v.at, "Outside functions, write the real type instead of auto: int, float, string, vec3...");
      if (v.byParen) fail(v.at, "Outside functions, write it with an equals sign: " + tname(v.type) + " " + v.name + " = ...");
      if (v.init) initVar(v.type, *v.init, v.at, v.byParen);
      else pushDefault(v.type);
      emit(STOREG, int(i));
      emit(POP);
    });
    emit(RET, 0);
    finish(pr.fns[0], entry);
    for (size_t i = 0; i < fns.size(); i++) guarded([&] {
      Fn& f = fns[i];
      curFn = &f;
      curOwner = f.owner;
      locals.clear(); scopes.clear();
      nextSlot = maxSlot = 0;
      int en = here();
      openScope();
      if (f.owner >= 0) { newLocal("this", 0); }
      for (auto& q : f.params) newLocal(q.name, q.type, q.isConst);
      line = f.at.line;
      for (auto& c : f.body->body) genStmt(*c);
      if (f.ret != Void) {
        if (!returns(*f.body)) fail(f.at, "'" + f.name + "' must return a " + tname(f.ret) + " at the end");
        emit(PUSHNIL);
        emit(RET, 1);
      } else emit(RET, 0);
      closeScope();
      finish(pr.fns[i + 1], en);
    });
    curOwner = -1;
  }
};
}  // namespace

std::shared_ptr<Program> compile(const std::string& src, const Api& api, std::vector<Diagnostic>& errors) {
  auto pr = std::make_shared<Program>();
  Compiler c(api, errors, *pr);
  c.run(src);
  return errors.empty() ? pr : nullptr;
}
const std::vector<int>& Program::handlers(const std::string& ev) const {
  auto [it, fresh] = handlers_.try_emplace(ev);
  if (!fresh) return it->second;
  for (size_t i = 1; i < fns.size(); i++) {
    const std::string& n = fns[i].name;
    if (n == ev || (n.size() > ev.size() + 1 && n.compare(0, ev.size(), ev) == 0 && n[ev.size()] == '_' && n.find_first_not_of("0123456789", ev.size() + 1) == std::string::npos)) it->second.push_back(int(i));
  }
  return it->second;
}
}  // namespace zino::script
