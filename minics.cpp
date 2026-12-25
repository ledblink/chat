#include "minics.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(ESP8266)
#include <pgmspace.h>
#define MINICS_STACK_LIMIT 2000   // caly stos petli ma 4096 B
#define MINICS_RESERVE 7000       // tyle pamieci zostaje dla WiFi i WWW
#else
#define PROGMEM
#define PSTR(text) (text)
#define strcmp_P strcmp
#define snprintf_P snprintf
#define memcpy_P memcpy
#define MINICS_STACK_LIMIT 200000
#define MINICS_RESERVE 0
#endif

#define FAIL(message) fail(PSTR(message))
#define FAIL_WITH(message, detail) fail(PSTR(message), detail)
#define RUNTIME(message) runtimeFail(PSTR(message))
#define IS(text) isWord(PSTR(text))

namespace {

enum Type : uint8_t {
    VOID_T, INT_T, FLOAT_T, BOOL_T, CHAR_T, BYTE_T, STRING_T, IMAGE_T, VAR_T,
    ARRAY = 0x10, NO_TYPE = 0xFF
};

enum Token : uint8_t {
    END = 0, WORD = 1, INT_LITERAL, FLOAT_LITERAL, CHAR_LITERAL, STRING_LITERAL, INTERPOLATED,
    EQUAL = 128, NOT_EQUAL, LESS_EQUAL, GREATER_EQUAL, AND_AND, OR_OR,
    INCREMENT, DECREMENT, SHIFT_LEFT, SHIFT_RIGHT, ASSIGN_OP
};

enum Op : uint8_t {
    PUSH8, PUSH16, PUSH32, PUSH_FLOAT, PUSH_CONST, PUSH_EMPTY,
    LOAD_GLOBAL, STORE_GLOBAL, LOAD_LOCAL, STORE_LOCAL, DUP, DUP2, POP,
    ADD_I, SUB_I, MUL_I, DIV_I, MOD_I, AND_I, OR_I, XOR_I, SHL_I, SHR_I, NEG_I, INV_I,
    ADD_F, SUB_F, MUL_F, DIV_F, MOD_F, NEG_F,
    LT_I, LE_I, GT_I, GE_I, EQ_I, NE_I, LT_F, LE_F, GT_F, GE_F, EQ_F, NE_F, EQ_S, NE_S, NOT,
    INT_TO_FLOAT, FLOAT_TO_INT, TO_BYTE, TO_TEXT, FORMAT, CONCAT,
    JUMP, JUMP_FALSE, JUMP_FALSE_KEEP, JUMP_TRUE_KEEP,
    CALL, ENTER, RETURN, RETURN_VALUE, NO_RETURN,
    NEW_ARRAY, CLONE_CONST, TAKE_CONST, INIT_ELEMENT, LOAD_ELEMENT, STORE_ELEMENT, LENGTH,
    NATIVE, HALT
};

enum Class : uint8_t {
    C_CONSOLE, C_MATH, C_RANDOM, C_THREAD, C_ENVIRONMENT, C_DISPLAY, C_IMAGES, C_SERIAL,
    C_INPUT, C_SOUND, C_UI, CLASS_COUNT, C_STRING, C_IMAGE, C_INT, C_FLOAT
};

struct ClassInfo { char name[12]; uint8_t module; };

const ClassInfo CLASSES[] PROGMEM = {
    {"Console", MiniCS::SYSTEM}, {"Math", MiniCS::SYSTEM}, {"Random", MiniCS::SYSTEM},
    {"Thread", MiniCS::SYSTEM}, {"Environment", MiniCS::SYSTEM}, {"Display", MiniCS::DISPLAY_OUT},
    {"Images", MiniCS::IMAGES}, {"Serial", MiniCS::SERIAL_PORT}, {"Input", MiniCS::INPUT_KEYS},
    {"Sound", MiniCS::SOUND}, {"UI", MiniCS::USER_INTERFACE}
};

enum Native : uint8_t {
    CONSOLE_WRITE, CONSOLE_LINE, CONSOLE_EMPTY_LINE,
    MATH_ABS, MATH_MIN, MATH_MAX, MATH_CLAMP, MATH_SQRT, MATH_SIN, MATH_COS, MATH_ATAN2,
    MATH_POW, MATH_FLOOR, MATH_CEILING, MATH_ROUND, MATH_PI,
    RANDOM_MAX, RANDOM_RANGE, THREAD_SLEEP, TICK_COUNT,
    DISPLAY_CLEAR, DISPLAY_SHOW, DISPLAY_COLOR, DISPLAY_PIXEL, DISPLAY_LINE, DISPLAY_RECT,
    DISPLAY_FILL_RECT, DISPLAY_CIRCLE, DISPLAY_FILL_CIRCLE, DISPLAY_TEXT, DISPLAY_TEXT_SIZE,
    DISPLAY_WIDTH, DISPLAY_HEIGHT,
    IMAGES_DRAW, IMAGES_DRAW_BYTES,
    SERIAL_WRITE, SERIAL_LINE, SERIAL_EMPTY_LINE, SERIAL_AVAILABLE, SERIAL_READ, SERIAL_READ_LINE,
    INPUT_OK, INPUT_UP, INPUT_DOWN, INPUT_LEFT, INPUT_RIGHT,
    INPUT_OK_P, INPUT_UP_P, INPUT_DOWN_P, INPUT_LEFT_P, INPUT_RIGHT_P, INPUT_USE, INPUT_RELEASE,
    SOUND_BEEP, SOUND_STOP,
    UI_EXIT, UI_HOME, UI_GAMES, UI_APPS, UI_SETTINGS, UI_LOCK, UI_UNLOCK, UI_IS_LOCKED, UI_TOP_BAR, UI_MESSAGE,
    STRING_SUB, STRING_SUB_LEN, STRING_INDEX, STRING_CONTAINS, STRING_UPPER, STRING_LOWER,
    IMAGE_WIDTH, IMAGE_HEIGHT, INT_PARSE, FLOAT_PARSE, NATIVE_COUNT
};

// Sygnatura: i int, f float, s string, a dowolny->string, n liczba (int lub float),
// m Image, y byte[]; "@" oznacza wlasciwosc bez nawiasow. result 'n' = typ argumentow.
struct NativeInfo { uint8_t owner; char name[16]; char args[7]; char result; };

const NativeInfo NATIVES[] PROGMEM = {
    {C_CONSOLE, "Write", "a", 'v'}, {C_CONSOLE, "WriteLine", "a", 'v'}, {C_CONSOLE, "WriteLine", "", 'v'},
    {C_MATH, "Abs", "n", 'n'}, {C_MATH, "Min", "nn", 'n'}, {C_MATH, "Max", "nn", 'n'},
    {C_MATH, "Clamp", "nnn", 'n'}, {C_MATH, "Sqrt", "f", 'f'}, {C_MATH, "Sin", "f", 'f'},
    {C_MATH, "Cos", "f", 'f'}, {C_MATH, "Atan2", "ff", 'f'}, {C_MATH, "Pow", "ff", 'f'},
    {C_MATH, "Floor", "f", 'f'}, {C_MATH, "Ceiling", "f", 'f'}, {C_MATH, "Round", "f", 'f'},
    {C_MATH, "PI", "@", 'f'},
    {C_RANDOM, "Next", "i", 'i'}, {C_RANDOM, "Next", "ii", 'i'},
    {C_THREAD, "Sleep", "i", 'v'}, {C_ENVIRONMENT, "TickCount", "@", 'i'},
    {C_DISPLAY, "Clear", "", 'v'}, {C_DISPLAY, "Show", "", 'v'}, {C_DISPLAY, "SetColor", "i", 'v'},
    {C_DISPLAY, "DrawPixel", "ii", 'v'}, {C_DISPLAY, "DrawLine", "iiii", 'v'},
    {C_DISPLAY, "DrawRect", "iiii", 'v'}, {C_DISPLAY, "FillRect", "iiii", 'v'},
    {C_DISPLAY, "DrawCircle", "iii", 'v'}, {C_DISPLAY, "FillCircle", "iii", 'v'},
    {C_DISPLAY, "DrawText", "iia", 'v'}, {C_DISPLAY, "DrawText", "iiai", 'v'},
    {C_DISPLAY, "Width", "@", 'i'}, {C_DISPLAY, "Height", "@", 'i'},
    {C_IMAGES, "Draw", "iim", 'v'}, {C_IMAGES, "Draw", "iiiiy", 'v'},
    {C_SERIAL, "Write", "a", 'v'}, {C_SERIAL, "WriteLine", "a", 'v'}, {C_SERIAL, "WriteLine", "", 'v'},
    {C_SERIAL, "Available", "", 'i'}, {C_SERIAL, "Read", "", 'i'}, {C_SERIAL, "ReadLine", "", 's'},
    {C_INPUT, "Ok", "@", 'b'}, {C_INPUT, "Up", "@", 'b'}, {C_INPUT, "Down", "@", 'b'},
    {C_INPUT, "Left", "@", 'b'}, {C_INPUT, "Right", "@", 'b'},
    {C_INPUT, "OkPressed", "@", 'b'}, {C_INPUT, "UpPressed", "@", 'b'}, {C_INPUT, "DownPressed", "@", 'b'},
    {C_INPUT, "LeftPressed", "@", 'b'}, {C_INPUT, "RightPressed", "@", 'b'},
    {C_INPUT, "Use", "", 'v'}, {C_INPUT, "Release", "", 'v'},
    {C_SOUND, "Beep", "ii", 'v'}, {C_SOUND, "Stop", "", 'v'},
    {C_UI, "Exit", "", 'v'}, {C_UI, "Home", "", 'v'}, {C_UI, "Games", "", 'v'}, {C_UI, "Apps", "", 'v'},
    {C_UI, "Settings", "", 'v'}, {C_UI, "Lock", "", 'v'}, {C_UI, "Unlock", "", 'v'}, {C_UI, "IsLocked", "@", 'b'},
    {C_UI, "TopBar", "a", 'v'}, {C_UI, "Message", "a", 'v'},
    {C_STRING, "Substring", "si", 's'}, {C_STRING, "Substring", "sii", 's'},
    {C_STRING, "IndexOf", "ss", 'i'}, {C_STRING, "Contains", "ss", 'b'},
    {C_STRING, "ToUpper", "s", 's'}, {C_STRING, "ToLower", "s", 's'},
    {C_IMAGE, "Width", "@", 'i'}, {C_IMAGE, "Height", "@", 'i'},
    {C_INT, "Parse", "s", 'i'}, {C_FLOAT, "Parse", "s", 'f'}
};

static_assert(sizeof(NATIVES) / sizeof(NATIVES[0]) == NATIVE_COUNT, "NATIVES must match enum Native");

NativeInfo nativeInfo(int index) {
    NativeInfo info;
    memcpy_P(&info, &NATIVES[index], sizeof(info));
    return info;
}

const char* typeName(uint8_t type) {
    switch (type) {
        case VOID_T: return "void";
        case INT_T: return "int";
        case FLOAT_T: return "float";
        case BOOL_T: return "bool";
        case CHAR_T: return "char";
        case BYTE_T: return "byte";
        case STRING_T: return "string";
        case IMAGE_T: return "Image";
        default: return "array";
    }
}

}  // namespace

// --------------------------------------------------
// BLEDY I LEKSER
// --------------------------------------------------

MiniCS::~MiniCS() {
    freeObjects();
    free(stack);
    free(globals);
}

void MiniCS::fail(const char* message, const char* detail) {
    if (failed) return;
    failed = true;
    errorAt = line;
    snprintf_P(errorText, sizeof(errorText), message, detail ? detail : "");
    token = END;
}

void MiniCS::readChar() {
    ch = host.readSource();
}

bool MiniCS::isWord(const char* text) const {
    return token == WORD && strcmp_P(word, text) == 0;
}

bool MiniCS::accept(uint8_t kind) {
    if (token != kind) return false;
    next();
    return true;
}

void MiniCS::expect(uint8_t kind, const char* message) {
    if (failed || accept(kind)) return;
    fail(message);
    errorAt = previousLine;   // brakujacy srednik nalezy do poprzedniej linii
}

bool MiniCS::checkDepth() {
    char here;
    long used = stackBase - &here;
    if (used < 0) used = -used;
    if (used > MINICS_STACK_LIMIT) FAIL("code is nested too deeply");
    return !failed;
}

void MiniCS::readEscape(char& c) {
    readChar();
    switch (ch) {
        case 'n': c = '\n'; break;
        case 'r': c = '\r'; break;
        case 't': c = '\t'; break;
        case '0': c = '\0'; break;
        case '\\': case '"': case '\'': c = (char)ch; break;
        default: FAIL("unknown escape sequence");
    }
    readChar();
}

void MiniCS::readString() {
    literal.count = 0;
    while (ch != '"') {
        if (ch < 0 || ch == '\n') { FAIL("unclosed string"); return; }
        char c = (char)ch;
        if (ch == '\\') readEscape(c); else readChar();
        if (failed) return;
        if (!literal.push(c)) { FAIL("out of memory"); return; }
    }
    readChar();
}

// Podczas szukania funkcji tresc $"..." trzeba pominac bez kompilowania.
void MiniCS::skipInterpolated() {
    int depth = 0;
    while (ch >= 0 && ch != '\n') {
        if (ch == '\\') { readChar(); readChar(); continue; }
        if (ch == '"') {
            readChar();
            if (depth == 0) return;
            while (ch >= 0 && ch != '"' && ch != '\n') {
                if (ch == '\\') readChar();
                readChar();
            }
        } else if (ch == '{') depth++;
        else if (ch == '}' && depth > 0) depth--;
        readChar();
    }
    FAIL("unclosed string");
}

void MiniCS::next() {
    if (failed) { token = END; return; }
    previousLine = line;
    if (pendingDot) { pendingDot = false; token = '.'; return; }

    for (;;) {
        while (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            if (ch == '\n') line++;
            readChar();
        }
        if (ch != '/') break;

        readChar();
        if (ch == '/') {
            while (ch >= 0 && ch != '\n') readChar();
        } else if (ch == '*') {
            int previous = 0;
            readChar();
            while (ch >= 0 && !(previous == '*' && ch == '/')) {
                if (ch == '\n') line++;
                previous = ch;
                readChar();
            }
            readChar();
        } else {
            if (ch == '=') { readChar(); token = ASSIGN_OP; assignOperator = '/'; }
            else token = '/';
            return;
        }
    }

    if (ch < 0) { token = END; return; }

    if (isalpha(ch) || ch == '_') {
        size_t length = 0;
        while (ch >= 0 && (isalnum(ch) || ch == '_')) {
            if (length >= sizeof(word) - 1) { FAIL("name is too long"); return; }
            word[length++] = (char)ch;
            readChar();
        }
        word[length] = '\0';
        token = WORD;
        return;
    }

    if (isdigit(ch)) {
        uint32_t value = 0;
        int first = ch;
        readChar();

        if (first == '0' && (ch == 'x' || ch == 'X' || ch == 'b' || ch == 'B')) {
            int radix = (ch == 'x' || ch == 'X') ? 16 : 2;
            int digits = 0;
            readChar();
            for (;; readChar()) {
                if (ch == '_') continue;
                int digit = ch >= 0 && isdigit(ch) ? ch - '0' : ch >= 0 && isxdigit(ch) ? tolower(ch) - 'a' + 10 : 99;
                if (digit >= radix) break;
                value = value * radix + digit;
                digits++;
            }
            if (!digits || (ch >= 0 && isalnum(ch))) { FAIL("invalid number"); return; }
            number = (int32_t)value;
            token = INT_LITERAL;
            return;
        }

        size_t length = 0;
        bool decimal = false;
        word[length++] = (char)first;
        while (ch >= 0 && (isdigit(ch) || ch == '_' || (ch == '.' && !decimal))) {
            if (ch == '.') {
                readChar();
                if (ch < 0 || !isdigit(ch)) { pendingDot = true; break; }
                if (length >= sizeof(word) - 2) { FAIL("invalid number"); return; }
                decimal = true;
                word[length++] = '.';
            }
            if (ch != '_') {
                if (length >= sizeof(word) - 1) { FAIL("invalid number"); return; }
                word[length++] = (char)ch;
            }
            readChar();
        }
        word[length] = '\0';
        if (!pendingDot && (ch == 'f' || ch == 'F' || ch == 'd' || ch == 'D')) { decimal = true; readChar(); }
        if (!pendingDot && ch >= 0 && (isalnum(ch) || ch == '_')) { FAIL("invalid number"); return; }

        if (decimal) {
            real = (float)atof(word);
            token = FLOAT_LITERAL;
        } else {
            for (size_t i = 0; i < length; i++) {
                if (value > 214748364u || (value == 214748364u && word[i] > '8')) { FAIL("number is too large"); return; }
                value = value * 10 + (word[i] - '0');
            }
            number = (int32_t)value;
            token = INT_LITERAL;
        }
        return;
    }

    if (ch == '"') {
        readChar();
        readString();
        if (!failed) token = STRING_LITERAL;
        return;
    }

    if (ch == '$') {
        readChar();
        if (ch != '"') { FAIL("expected \" after $"); return; }
        readChar();
        token = INTERPOLATED;
        return;
    }

    if (ch == '\'') {
        readChar();
        char c = (char)ch;
        if (ch == '\\') readEscape(c); else readChar();
        if (failed) return;
        if (ch != '\'') { FAIL("invalid character literal"); return; }
        readChar();
        number = (uint8_t)c;
        token = CHAR_LITERAL;
        return;
    }

    int c = ch;
    readChar();
    token = (uint8_t)c;

    switch (c) {
        case '+': case '-': case '&': case '|':
            if (ch == c) {
                readChar();
                token = c == '+' ? INCREMENT : c == '-' ? DECREMENT : c == '&' ? AND_AND : OR_OR;
                return;
            }
            break;
        case '*': case '%': case '^': break;
        case '=': if (ch == '=') { readChar(); token = EQUAL; } return;
        case '!': if (ch == '=') { readChar(); token = NOT_EQUAL; } return;
        case '<': case '>':
            if (ch == '=') { readChar(); token = c == '<' ? LESS_EQUAL : GREATER_EQUAL; return; }
            if (ch != c) return;
            readChar();
            token = c == '<' ? SHIFT_LEFT : SHIFT_RIGHT;
            break;
        case '(': case ')': case '{': case '}': case '[': case ']':
        case ';': case ',': case '.': case ':': case '?': case '~': return;
        default: FAIL("unexpected character"); return;
    }

    if (ch == '=') {
        readChar();
        assignOperator = token;
        token = ASSIGN_OP;
    }
}

// --------------------------------------------------
// GENEROWANIE KODU
// --------------------------------------------------

void MiniCS::emit(uint8_t value) {
    if (failed) return;
    if (code.count >= 16000) FAIL("program is too large");
    else if (!code.push(value)) FAIL("out of memory");
}

void MiniCS::emit16(uint16_t value) {
    emit(value & 0xFF);
    emit(value >> 8);
}

void MiniCS::emitPush(int32_t value) {
    if (value >= -128 && value <= 127) { emit(PUSH8); emit((uint8_t)value); }
    else if (value >= -32768 && value <= 32767) { emit(PUSH16); emit16((uint16_t)value); }
    else { emit(PUSH32); emit16((uint32_t)value & 0xFFFF); emit16((uint32_t)value >> 16); }
}

uint16_t MiniCS::emitJump(uint8_t op, uint16_t target) {
    emit(op);
    uint16_t at = code.count;
    emit16(target);
    return at;
}

void MiniCS::patch(uint16_t at) {
    if (failed) return;
    code.items[at] = code.count & 0xFF;
    code.items[at + 1] = code.count >> 8;
}

// Niewypelnione skoki break/continue tworza liste w miejscu swoich adresow.
void MiniCS::patchChain(uint16_t at, uint16_t target) {
    while (!failed && at != 0xFFFF) {
        uint16_t following = code.items[at] | (code.items[at + 1] << 8);
        code.items[at] = target & 0xFF;
        code.items[at + 1] = target >> 8;
        at = following;
    }
}

uint16_t MiniCS::addName() {
    uint16_t at = names.count;
    const char* c = word;
    do {
        if (!names.push(*c)) { FAIL("out of memory"); return 0; }
    } while (*c++);
    return at;
}

int MiniCS::findSymbol() const {
    for (int i = (int)symbols.count - 1; i >= 0; i--) {
        if (strcmp(names.items + symbols.items[i].name, word) == 0) return i;
    }
    return -1;
}

int MiniCS::findFunction() const {
    for (size_t i = 0; i < functions.count; i++) {
        if (strcmp(names.items + functions.items[i].name, word) == 0) return (int)i;
    }
    return -1;
}

int MiniCS::findClass() const {
    for (int i = 0; i < CLASS_COUNT; i++) {
        if (strcmp_P(word, CLASSES[i].name) == 0) return i;
    }
    return -1;
}

int MiniCS::findBuiltin(int classIndex) const {
    for (int i = 0; i < NATIVE_COUNT; i++) {
        NativeInfo info = nativeInfo(i);
        if (info.owner == classIndex && strcmp(info.name, word) == 0) return i;
    }
    return -1;
}

void MiniCS::declare(uint16_t name, uint8_t type, bool constant) {
    if (failed) return;

    for (int i = (int)symbols.count - 1; i >= 0; i--) {
        if (strcmp(names.items + symbols.items[i].name, names.items + name) == 0 &&
            symbols.items[i].global == !inFunction) {
            FAIL_WITH("'%s' is already declared", names.items + name);
            return;
        }
    }

    if (nextSlot >= (inFunction ? 100 : GLOBAL_COUNT)) { FAIL("too many variables"); return; }

    Symbol symbol = {name, type, (uint8_t)nextSlot, !inFunction, constant};
    if (!symbols.push(symbol)) { FAIL("out of memory"); return; }
    if (++nextSlot > slotPeak) slotPeak = nextSlot;
}

void MiniCS::loadSymbol(const Symbol& s) {
    emit(s.global ? LOAD_GLOBAL : LOAD_LOCAL);
    emit(s.slot);
}

void MiniCS::storeSymbol(const Symbol& s) {
    emit(s.global ? STORE_GLOBAL : STORE_LOCAL);
    emit(s.slot);
}

void MiniCS::emitString(const char* text, size_t length) {
    if (failed) return;
    if (length == 0) { emit(PUSH_EMPTY); return; }

    size_t index = 0;
    for (; index < constants.count; index++) {
        Object* o = constants.items[index];
        if (o && o->type == STRING_T && o->length == length && memcmp(o->data, text, length) == 0) break;
    }

    if (index == constants.count) {
        Object* o = newObject(STRING_T, length, length + 1);
        if (!o) return;
        memcpy(o->data, text, length);
        o->data[length] = '\0';
        if (!constants.push(o)) { FAIL("out of memory"); return; }
    }

    emit(PUSH_CONST);
    emit16(index);
}

// Jesli od start powstala tylko jedna stala, zwraca jej wartosc i cofa kod.
bool MiniCS::takeConstant(uint16_t start, int32_t& bits) {
    if (failed) return false;
    size_t size = code.count - start;
    const uint8_t* c = code.items + start;

    if (size == 2 && c[0] == PUSH8) bits = (int8_t)c[1];
    else if (size == 3 && c[0] == PUSH16) bits = (int16_t)(c[1] | (c[2] << 8));
    else if (size == 5 && (c[0] == PUSH32 || c[0] == PUSH_FLOAT)) {
        bits = (int32_t)((uint32_t)c[1] | ((uint32_t)c[2] << 8) | ((uint32_t)c[3] << 16) | ((uint32_t)c[4] << 24));
    } else return false;

    code.count = start;
    return true;
}

// --------------------------------------------------
// TYPY
// --------------------------------------------------

bool MiniCS::isReference(uint8_t type) {
    return type == STRING_T || type == IMAGE_T || (type & ARRAY);
}

bool MiniCS::isInteger(uint8_t type) {
    return type == INT_T || type == BYTE_T || type == CHAR_T;
}

uint8_t MiniCS::typeWord() const {
    if (token != WORD) return NO_TYPE;
    if (IS("int")) return INT_T;
    if (IS("float") || IS("double")) return FLOAT_T;
    if (IS("bool")) return BOOL_T;
    if (IS("string")) return STRING_T;
    if (IS("byte")) return BYTE_T;
    if (IS("char")) return CHAR_T;
    if (IS("void")) return VOID_T;
    if (IS("var")) return VAR_T;
    if (IS("Image")) return IMAGE_T;
    return NO_TYPE;
}

uint8_t MiniCS::parseType() {
    uint8_t type = typeWord();
    if (type == NO_TYPE) { FAIL("expected a type"); return INT_T; }
    if (type == IMAGE_T && !(usedModules & IMAGES)) FAIL("add 'using Images;' to use Image");
    next();

    if (token == '[') {
        next();
        expect(']', PSTR("expected ]"));
        if (type == VOID_T || type == VAR_T || type == IMAGE_T) FAIL("this array type is not supported");
        type |= ARRAY;
    }
    return type;
}

void MiniCS::convert(uint8_t from, uint8_t to, uint8_t depth) {
    if (failed || from == to) return;
    if (to == INT_T && isInteger(from)) return;
    if (to == FLOAT_T && isInteger(from)) { emit(INT_TO_FLOAT); emit(depth); return; }
    if (to == BYTE_T && isInteger(from)) { emit(TO_BYTE); emit(depth); return; }

    char detail[24];
    snprintf_P(detail, sizeof(detail), PSTR("%s to %s"), typeName(from), typeName(to));
    FAIL_WITH("cannot convert %s", detail);
}

void MiniCS::toText(uint8_t type, uint8_t depth) {
    if (type == STRING_T) return;
    if (type == VOID_T || isReference(type)) { FAIL("this value cannot be used as text"); return; }
    emit(TO_TEXT);
    emit(type);
    emit(depth);
}

uint8_t MiniCS::binary(uint8_t op, uint8_t left, uint8_t right) {
    if (failed) return INT_T;

    if (op == '+' && (left == STRING_T || right == STRING_T)) {
        toText(left, 1);
        toText(right, 0);
        emit(CONCAT);
        return STRING_T;
    }

    bool equality = op == EQUAL || op == NOT_EQUAL;

    if (left == STRING_T && right == STRING_T && equality) {
        emit(op == EQUAL ? EQ_S : NE_S);
        return BOOL_T;
    }

    if (left == BOOL_T && right == BOOL_T && (equality || op == '&' || op == '|' || op == '^')) {
        emit(op == EQUAL ? EQ_I : op == NOT_EQUAL ? NE_I : op == '&' ? AND_I : op == '|' ? OR_I : XOR_I);
        return BOOL_T;
    }

    bool leftFloat = left == FLOAT_T, rightFloat = right == FLOAT_T;
    bool floating = leftFloat || rightFloat;

    if ((!leftFloat && !isInteger(left)) || (!rightFloat && !isInteger(right))) {
        FAIL("operator cannot be used with these types");
        return INT_T;
    }

    if (floating) {
        if (!leftFloat) convert(left, FLOAT_T, 1);
        if (!rightFloat) convert(right, FLOAT_T, 0);
    }

    switch (op) {
        case '+': emit(floating ? ADD_F : ADD_I); break;
        case '-': emit(floating ? SUB_F : SUB_I); break;
        case '*': emit(floating ? MUL_F : MUL_I); break;
        case '/': emit(floating ? DIV_F : DIV_I); break;
        case '%': emit(floating ? MOD_F : MOD_I); break;
        case '<': emit(floating ? LT_F : LT_I); return BOOL_T;
        case '>': emit(floating ? GT_F : GT_I); return BOOL_T;
        case LESS_EQUAL: emit(floating ? LE_F : LE_I); return BOOL_T;
        case GREATER_EQUAL: emit(floating ? GE_F : GE_I); return BOOL_T;
        case EQUAL: emit(floating ? EQ_F : EQ_I); return BOOL_T;
        case NOT_EQUAL: emit(floating ? NE_F : NE_I); return BOOL_T;
        default:
            if (floating) { FAIL("operator needs int values"); return INT_T; }
            emit(op == '&' ? AND_I : op == '|' ? OR_I : op == '^' ? XOR_I : op == SHIFT_LEFT ? SHL_I : SHR_I);
    }
    return floating ? FLOAT_T : INT_T;
}

// --------------------------------------------------
// WYRAZENIA
// --------------------------------------------------

static int precedenceOf(uint8_t token) {
    switch (token) {
        case OR_OR: return 1;
        case AND_AND: return 2;
        case '|': return 3;
        case '^': return 4;
        case '&': return 5;
        case EQUAL: case NOT_EQUAL: return 6;
        case '<': case '>': case LESS_EQUAL: case GREATER_EQUAL: return 7;
        case SHIFT_LEFT: case SHIFT_RIGHT: return 8;
        case '+': case '-': return 9;
        case '*': case '/': case '%': return 10;
        default: return 0;
    }
}

uint8_t MiniCS::expression(int precedence) {
    if (!checkDepth()) return INT_T;
    uint8_t left = unary();

    for (;;) {
        uint8_t op = token;
        int strength = precedenceOf(op);
        if (failed || strength == 0 || strength <= precedence) break;
        next();

        if (op == AND_AND || op == OR_OR) {
            convert(left, BOOL_T, 0);
            uint16_t skip = emitJump(op == AND_AND ? JUMP_FALSE_KEEP : JUMP_TRUE_KEEP);
            convert(expression(strength), BOOL_T, 0);
            patch(skip);
            left = BOOL_T;
        } else {
            left = binary(op, left, expression(strength));
        }
    }

    if (precedence == 0 && token == '?') {
        next();
        convert(left, BOOL_T, 0);
        uint16_t otherwise = emitJump(JUMP_FALSE);
        left = expression();
        expect(':', PSTR("expected :"));
        uint16_t end = emitJump(JUMP);
        patch(otherwise);
        uint8_t right = expression();
        if (isInteger(left) && isInteger(right)) { if (left != right) left = INT_T; }
        else convert(right, left, 0);
        patch(end);
    }

    return left;
}

uint8_t MiniCS::unary() {
    if (!checkDepth()) return INT_T;
    uint8_t op = token;

    if (op == '-' || op == '+' || op == '~' || op == '!') {
        next();
        uint16_t start = code.count;
        uint8_t type = unary();

        if (op == '!') { convert(type, BOOL_T, 0); emit(NOT); return BOOL_T; }
        if (op == '~') { convert(type, INT_T, 0); emit(INV_I); return INT_T; }
        if (type != FLOAT_T) { convert(type, INT_T, 0); type = INT_T; }
        if (op == '+') return type;

        int32_t bits;
        if (type == INT_T && takeConstant(start, bits)) emitPush((int32_t)(0u - (uint32_t)bits));
        else if (type == FLOAT_T && takeConstant(start, bits)) {
            uint32_t negative = (uint32_t)bits ^ 0x80000000u;
            emit(PUSH_FLOAT); emit16(negative & 0xFFFF); emit16(negative >> 16);
        } else emit(type == FLOAT_T ? NEG_F : NEG_I);
        return type;
    }

    if (op == INCREMENT || op == DECREMENT) {
        next();
        int index = token == WORD ? findSymbol() : -1;
        if (index < 0) { FAIL("expected a variable"); return INT_T; }
        Symbol s = symbols.items[index];
        if (s.constant) FAIL("cannot change a const");
        next();
        loadSymbol(s);
        emitPush(1);
        convert(binary(op == INCREMENT ? '+' : '-', s.type, INT_T), s.type == CHAR_T ? (uint8_t)INT_T : s.type, 0);
        emit(DUP);
        storeSymbol(s);
        return s.type;
    }

    if (op == '(') {
        next();
        uint8_t target = typeWord();
        if (target == NO_TYPE) {
            uint8_t type = expression();
            expect(')', PSTR("expected )"));
            return postfix(type);
        }

        next();
        expect(')', PSTR("expected )"));
        uint8_t type = unary();
        if (failed || type == target) return target;

        bool numeric = type == FLOAT_T || isInteger(type);
        if (!numeric || (target != FLOAT_T && !isInteger(target))) { FAIL("invalid cast"); return target; }
        if (target == FLOAT_T) convert(type, FLOAT_T, 0);
        else {
            if (type == FLOAT_T) emit(FLOAT_TO_INT);
            if (target != INT_T) { emit(TO_BYTE); emit(0); }
        }
        return target;
    }

    return primary();
}

uint8_t MiniCS::primary() {
    switch (token) {
        case INT_LITERAL: emitPush(number); next(); return postfix(INT_T);
        case CHAR_LITERAL: emitPush(number); next(); return postfix(CHAR_T);
        case FLOAT_LITERAL: {
            uint32_t bits;
            memcpy(&bits, &real, sizeof(bits));
            emit(PUSH_FLOAT); emit16(bits & 0xFFFF); emit16(bits >> 16);
            next();
            return postfix(FLOAT_T);
        }
        case STRING_LITERAL:
            emitString(literal.items, literal.count);
            next();
            return postfix(STRING_T);
        case INTERPOLATED: return postfix(interpolated());
        case WORD: return wordExpression();
        default: FAIL("expected a value"); return INT_T;
    }
}

uint8_t MiniCS::interpolated() {
    bool first = true;

    for (;;) {
        literal.count = 0;

        while (ch != '"') {
            if (ch < 0 || ch == '\n') { FAIL("unclosed string"); return STRING_T; }
            char c = (char)ch;
            if (ch == '\\') readEscape(c);
            else {
                readChar();
                if (c == '{' || c == '}') {
                    if (ch == c) readChar();
                    else if (c == '{') goto value;
                    else { FAIL("unexpected } in string"); return STRING_T; }
                }
            }
            if (failed) return STRING_T;
            if (!literal.push(c)) { FAIL("out of memory"); return STRING_T; }
        }

        if (first || literal.count) {
            emitString(literal.items, literal.count);
            if (!first) emit(CONCAT);
        }
        readChar();
        next();
        return STRING_T;

    value:
        if (first || literal.count) {
            emitString(literal.items, literal.count);
            if (!first) emit(CONCAT);
        }
        first = false;

        next();
        uint8_t type = expression();

        if (token == ':') {
            next();
            if (token != WORD || word[0] != 'F' || !isdigit((uint8_t)word[1]) || word[2]) FAIL("only :F0 to :F9 formats are supported");
            uint8_t digits = word[1] - '0';
            next();
            convert(type, FLOAT_T, 0);
            emit(FORMAT); emit(digits);
        } else toText(type, 0);

        emit(CONCAT);
        // Po '}' czytamy dalej surowy tekst, wiec bez next().
        if (token != '}') { FAIL("expected } in string"); return STRING_T; }
    }
}

int MiniCS::arguments(uint8_t* types, int count) {
    expect('(', PSTR("expected ("));
    while (!failed && token != ')') {
        if (count >= 8) { FAIL("too many arguments"); break; }
        types[count++] = expression();
        if (token != ')') expect(',', PSTR("expected , or )"));
    }
    expect(')', PSTR("expected )"));
    return count;
}

uint8_t MiniCS::builtin(int first, uint8_t receiver) {
    uint8_t types[8];
    int count = 0;
    if (receiver != NO_TYPE) types[count++] = receiver;

    next();
    if (failed) return INT_T;

    if (nativeInfo(first).args[0] == '@') {
        emit(NATIVE); emit(first); emit(count | 0x80);
        char result = nativeInfo(first).result;
        return result == 'i' ? INT_T : result == 'f' ? FLOAT_T : BOOL_T;
    }

    count = arguments(types, count);
    if (failed) return INT_T;

    NativeInfo info = nativeInfo(first);
    int id = first;

    // Przeciazenia roznia sie tylko liczba argumentow i leza obok siebie.
    while ((int)strlen(info.args) != count) {
        NativeInfo other;
        if (++id < NATIVE_COUNT) other = nativeInfo(id);
        if (id >= NATIVE_COUNT || other.owner != info.owner || strcmp(other.name, info.name) != 0) {
            FAIL_WITH("wrong number of arguments for %s", info.name);
            return INT_T;
        }
        info = other;
    }

    uint8_t common = INT_T;
    for (int i = 0; i < count; i++) if (types[i] == FLOAT_T) common = FLOAT_T;

    for (int i = 0; i < count; i++) {
        uint8_t depth = count - 1 - i;
        switch (info.args[i]) {
            case 'i': convert(types[i], INT_T, depth); break;
            case 'f': convert(types[i], FLOAT_T, depth); break;
            case 's': convert(types[i], STRING_T, depth); break;
            case 'm': convert(types[i], IMAGE_T, depth); break;
            case 'y': convert(types[i], ARRAY | BYTE_T, depth); break;
            case 'n': convert(types[i], common, depth); break;
            case 'a': toText(types[i], depth); break;
        }
    }

    // Typ argumentow Abs/Min/Max/Clamp trafia do bitu 0x40.
    emit(NATIVE);
    emit(id);
    emit(count | (info.result == 'v' ? 0 : 0x80) | (info.result == 'n' && common == FLOAT_T ? 0x40 : 0));

    switch (info.result) {
        case 'v': return VOID_T;
        case 'i': return INT_T;
        case 'f': return FLOAT_T;
        case 'b': return BOOL_T;
        case 's': return STRING_T;
        default: return common;
    }
}

uint8_t MiniCS::callFunction(int index) {
    uint8_t types[8];
    int count = arguments(types, 0);
    if (failed) return INT_T;

    const Function& f = functions.items[index];
    if (count != f.argc) { FAIL_WITH("wrong number of arguments for %s", names.items + f.name); return INT_T; }
    for (int i = 0; i < count; i++) convert(types[i], f.args[i], count - 1 - i);

    emit(CALL);
    emit(index);
    return f.result;
}

uint8_t MiniCS::wordExpression() {
    int index = findSymbol();

    if (index >= 0) {
        Symbol s = symbols.items[index];
        next();
        loadSymbol(s);

        if (token == INCREMENT || token == DECREMENT) {
            if (s.constant) FAIL("cannot change a const");
            uint8_t op = token == INCREMENT ? '+' : '-';
            next();
            emit(DUP);
            emitPush(1);
            convert(binary(op, s.type, INT_T), s.type == CHAR_T ? (uint8_t)INT_T : s.type, 0);
            storeSymbol(s);
            return s.type;
        }
        return postfix(s.type);
    }

    if (IS("true") || IS("false")) {
        emitPush(IS("true"));
        next();
        return BOOL_T;
    }

    if (IS("new")) return newExpression();

    index = findFunction();
    if (index >= 0) {
        next();
        return postfix(callFunction(index));
    }

    int owner = findClass();
    if (owner >= 0) {
        ClassInfo info;
        memcpy_P(&info, &CLASSES[owner], sizeof(info));
        if (!(usedModules & info.module)) {
            const char* module = info.module == SYSTEM ? "System" : info.name;
            FAIL_WITH("add 'using %s;' at the top", module);
            return INT_T;
        }
    } else if (IS("int")) owner = C_INT;
    else if (IS("float")) owner = C_FLOAT;
    else { FAIL_WITH("unknown name '%s'", word); return INT_T; }

    next();
    expect('.', PSTR("expected ."));
    index = token == WORD ? findBuiltin(owner) : -1;
    if (index < 0) { FAIL_WITH("unknown member '%s'", word); return INT_T; }
    return postfix(builtin(index, NO_TYPE));
}

uint8_t MiniCS::newExpression() {
    next();
    uint8_t element = typeWord();

    if (element == IMAGE_T) {
        parseType();
        if (accept('(')) expect(')', PSTR("expected )"));
        imageLiteral();
        return IMAGE_T;
    }

    if (element == NO_TYPE || element == VOID_T || element == VAR_T) {
        FAIL("only arrays and Image can be created with new");
        return INT_T;
    }

    next();
    expect('[', PSTR("expected ["));

    if (accept(']')) {
        arrayLiteral(element);
    } else {
        convert(expression(), INT_T, 0);
        expect(']', PSTR("expected ]"));
        emit(NEW_ARRAY);
        emit(element);
    }
    return element | ARRAY;
}

uint8_t MiniCS::postfix(uint8_t type) {
    while (!failed && (token == '.' || token == '[')) {
        if (accept('[')) {
            if (type != STRING_T && !(type & ARRAY)) { FAIL("only arrays and strings can be indexed"); return INT_T; }
            convert(expression(), INT_T, 0);
            expect(']', PSTR("expected ]"));
            emit(LOAD_ELEMENT);
            type = type == STRING_T ? (uint8_t)CHAR_T : (uint8_t)(type & ~ARRAY);
            continue;
        }

        next();

        if (IS("Length") && (type == STRING_T || (type & ARRAY))) {
            next();
            emit(LENGTH);
            type = INT_T;
        } else if (IS("ToString")) {
            next();
            expect('(', PSTR("expected ("));
            if (token == STRING_LITERAL) {
                if (literal.count != 2 || literal.items[0] != 'F' || !isdigit((uint8_t)literal.items[1])) FAIL("only F0 to F9 formats are supported");
                uint8_t digits = failed ? 0 : literal.items[1] - '0';
                next();
                convert(type, FLOAT_T, 0);
                emit(FORMAT); emit(digits);
            } else toText(type, 0);
            expect(')', PSTR("expected )"));
            type = STRING_T;
        } else {
            int index = type == STRING_T ? findBuiltin(C_STRING) : type == IMAGE_T ? findBuiltin(C_IMAGE) : -1;
            if (index < 0) { FAIL_WITH("unknown member '%s'", word); return INT_T; }
            type = builtin(index, type);
        }
    }
    return type;
}

// Stale elementy trafiaja od razu do danych programu, reszta jest liczona w biegu.
void MiniCS::arrayLiteral(uint8_t element) {
    expect('{', PSTR("expected {"));
    if (failed) return;

    bool once = !inFunction && blockDepth == 0 && loopDepth == 0;
    uint16_t slot = constants.count;
    if (!constants.push(nullptr)) { FAIL("out of memory"); return; }
    emit(once ? TAKE_CONST : CLONE_CONST);
    emit16(slot);

    Buffer<uint8_t> data;
    size_t size = elementSize(element);
    uint32_t count = 0;

    while (!failed && token != '}') {
        uint16_t start = code.count;
        uint8_t type = expression();
        uint8_t bytes[sizeof(void*)] = {};
        int32_t bits;

        if (failed) return;

        if (element == STRING_T && type == STRING_T && code.count - start == 3 && code.items[start] == PUSH_CONST) {
            Object* text = constants.items[code.items[start + 1] | (code.items[start + 2] << 8)];
            memcpy(bytes, &text, sizeof(text));
            code.count = start;
        } else if ((type == element || (isInteger(type) && (element == INT_T || element == BYTE_T || element == FLOAT_T))) &&
                   !isReference(type) && takeConstant(start, bits)) {
            if (element == FLOAT_T && type != FLOAT_T) {
                float value = (float)bits;
                memcpy(bytes, &value, sizeof(value));
            } else if (size == 1) bytes[0] = (uint8_t)bits;
            else memcpy(bytes, &bits, sizeof(bits));
        } else {
            convert(type, element, 0);
            emit(INIT_ELEMENT);
            emit16(count);
        }

        for (size_t i = 0; i < size; i++) {
            if (!data.push(bytes[i])) { FAIL("out of memory"); return; }
        }
        if (++count > 4096) { FAIL("array is too large"); return; }
        if (token != '}') expect(',', PSTR("expected , or }"));
    }
    expect('}', PSTR("expected }"));
    if (failed) return;

    Object* object = newObject(element | ARRAY, count, data.count);
    if (!object) return;
    if (data.count) memcpy(object->data, data.items, data.count);
    constants.items[slot] = object;
}

void MiniCS::imageLiteral() {
    expect('{', PSTR("expected {"));

    Buffer<uint8_t> data;
    size_t width = 0;
    uint16_t height = 0;

    while (!failed && token != '}') {
        if (token != STRING_LITERAL) { FAIL("an Image needs rows of text"); return; }
        if (height == 0) width = literal.count;
        if (literal.count != width || width == 0) { FAIL("all Image rows must have the same length"); return; }
        if (width > 128 || height >= 64) { FAIL("Image can be at most 128x64"); return; }

        for (size_t x = 0; x < width; x += 8) {
            uint8_t bits = 0;
            for (size_t i = x; i < x + 8 && i < width; i++) {
                char c = literal.items[i];
                if (c != '.' && c != ' ' && c != '0' && c != '_') bits |= 0x80 >> (i - x);
            }
            if (!data.push(bits)) { FAIL("out of memory"); return; }
        }

        height++;
        next();
        if (token != '}') expect(',', PSTR("expected , or }"));
    }
    expect('}', PSTR("expected }"));
    if (failed) return;
    if (height == 0) { FAIL("an Image needs rows of text"); return; }

    Object* object = newObject(IMAGE_T, data.count, data.count);
    if (!object) return;
    memcpy(object->data, data.items, data.count);
    object->width = width;
    object->height = height;

    uint16_t slot = constants.count;
    if (!constants.push(object)) { FAIL("out of memory"); return; }
    emit(PUSH_CONST);
    emit16(slot);
}

// --------------------------------------------------
// INSTRUKCJE
// --------------------------------------------------

void MiniCS::usings() {
    while (!failed && IS("using")) {
        next();
        if (IS("System")) usedModules |= SYSTEM;
        else {
            int index = token == WORD ? findClass() : -1;
            ClassInfo info = {};
            if (index >= 0) memcpy_P(&info, &CLASSES[index], sizeof(info));
            if (index < 0 || info.module == SYSTEM) { FAIL_WITH("unknown using '%s'", word); return; }
            usedModules |= info.module;
        }
        next();
        while (accept('.')) next();   // np. System.Threading
        expect(';', PSTR("expected ;"));
    }
}

// Pierwszy przebieg: naglowki funkcji, zeby mozna je bylo wolac przed definicja.
void MiniCS::scanFunctions() {
    int depth = 0;

    while (!failed && token != END) {
        if (token == INTERPOLATED) { skipInterpolated(); next(); continue; }
        if (token == '{') depth++;
        if (token == '}') depth--;

        uint8_t type = depth == 0 ? typeWord() : (uint8_t)NO_TYPE;
        next();
        if (type == NO_TYPE) continue;

        if (token == '[') {
            next();
            if (!accept(']')) continue;
            type |= ARRAY;
        }
        if (token != WORD) continue;

        Function f = {};
        bool duplicate = findFunction() >= 0;
        size_t mark = names.count;
        f.name = addName();
        next();
        if (token != '(') { names.count = mark; continue; }
        if (duplicate) { FAIL_WITH("function '%s' already exists", names.items + f.name); return; }
        if (type == VAR_T) { FAIL("var cannot be a function type"); return; }

        f.result = type;
        next();
        while (!failed && token != ')') {
            uint8_t argument = parseType();
            if (argument == VOID_T || argument == VAR_T) { FAIL("invalid parameter type"); return; }
            if (f.argc >= 8) { FAIL("too many parameters"); return; }
            f.args[f.argc++] = argument;
            if (token != WORD) { FAIL("expected a parameter name"); return; }
            next();
            if (token != ')') expect(',', PSTR("expected , or )"));
        }

        if (functions.count >= 64 || !functions.push(f)) FAIL("too many functions");
    }
}

void MiniCS::block() {
    size_t symbolMark = symbols.count, nameMark = names.count;
    uint16_t slotMark = nextSlot;

    next();
    blockDepth++;
    while (!failed && token != '}') {
        if (token == END) { FAIL("missing }"); return; }
        statement();
    }
    blockDepth--;
    next();

    symbols.count = symbolMark;
    names.count = nameMark;
    nextSlot = slotMark;
}

void MiniCS::closeLoop(uint16_t breaks, uint16_t continues, uint16_t continueTarget) {
    patchChain(continueChain, continueTarget);
    patchChain(breakChain, code.count);
    breakChain = breaks;
    continueChain = continues;
    loopDepth--;
}

void MiniCS::ifStatement() {
    next();
    expect('(', PSTR("expected ("));
    convert(expression(), BOOL_T, 0);
    expect(')', PSTR("expected )"));

    uint16_t otherwise = emitJump(JUMP_FALSE);
    statement();

    if (IS("else")) {
        next();
        uint16_t end = emitJump(JUMP);
        patch(otherwise);
        statement();
        patch(end);
    } else patch(otherwise);
}

void MiniCS::whileStatement() {
    uint16_t breaks = breakChain, continues = continueChain, start = code.count;
    breakChain = continueChain = 0xFFFF;
    loopDepth++;

    next();
    expect('(', PSTR("expected ("));
    convert(expression(), BOOL_T, 0);
    expect(')', PSTR("expected )"));
    uint16_t end = emitJump(JUMP_FALSE);
    statement();
    emitJump(JUMP, start);
    patch(end);
    closeLoop(breaks, continues, start);
}

void MiniCS::doStatement() {
    uint16_t breaks = breakChain, continues = continueChain, start = code.count;
    breakChain = continueChain = 0xFFFF;
    loopDepth++;

    next();
    statement();
    uint16_t condition = code.count;
    if (!IS("while")) { FAIL("expected while"); return; }
    next();
    expect('(', PSTR("expected ("));
    convert(expression(), BOOL_T, 0);
    expect(')', PSTR("expected )"));
    expect(';', PSTR("expected ;"));
    uint16_t end = emitJump(JUMP_FALSE);
    emitJump(JUMP, start);
    patch(end);
    closeLoop(breaks, continues, condition);
}

void MiniCS::forStatement() {
    size_t symbolMark = symbols.count, nameMark = names.count;
    uint16_t slotMark = nextSlot, breaks = breakChain, continues = continueChain;
    breakChain = continueChain = 0xFFFF;
    loopDepth++;

    next();
    expect('(', PSTR("expected ("));
    if (token != ';') {
        if (typeWord() != NO_TYPE) declaration(false);
        else { simpleStatement(); expect(';', PSTR("expected ;")); }
    } else next();

    uint16_t condition = code.count;
    if (token == ';') emitPush(1);
    else convert(expression(), BOOL_T, 0);
    expect(';', PSTR("expected ;"));
    uint16_t end = emitJump(JUMP_FALSE);
    uint16_t body = emitJump(JUMP);

    uint16_t step = code.count;
    if (token != ')') simpleStatement();
    while (accept(',')) simpleStatement();
    expect(')', PSTR("expected )"));
    emitJump(JUMP, condition);

    patch(body);
    statement();
    emitJump(JUMP, step);
    patch(end);
    closeLoop(breaks, continues, step);

    symbols.count = symbolMark;
    names.count = nameMark;
    nextSlot = slotMark;
}

void MiniCS::functionBody(uint16_t name) {
    if (inFunction || blockDepth || loopDepth) { FAIL("functions must be at the top level"); return; }

    strncpy(word, names.items + name, sizeof(word) - 1);
    int index = findFunction();
    if (index < 0) { FAIL("invalid function"); return; }

    size_t symbolMark = symbols.count, nameMark = names.count;
    uint16_t slotMark = nextSlot, peakMark = slotPeak;
    uint16_t skip = emitJump(JUMP);

    inFunction = true;
    nextSlot = slotPeak = 0;
    functionResult = functions.items[index].result;
    functions.items[index].address = code.count;
    functions.items[index].defined = true;

    next();
    while (!failed && token != ')') {
        uint8_t type = parseType();
        uint16_t argument = addName();
        next();
        declare(argument, type, false);
        if (token != ')') expect(',', PSTR("expected , or )"));
    }
    next();

    emit(ENTER);
    uint16_t locals = code.count;
    emit(0);
    uint8_t argc = nextSlot;

    if (token != '{') { FAIL("expected {"); return; }
    block();
    emit(functionResult == VOID_T ? RETURN : NO_RETURN);
    if (failed) return;

    code.items[locals] = slotPeak - argc;
    patch(skip);

    inFunction = false;
    symbols.count = symbolMark;
    names.count = nameMark;
    nextSlot = slotMark;
    slotPeak = peakMark;
}

void MiniCS::declaration(bool constant) {
    uint8_t type = parseType();
    if (failed) return;

    for (;;) {
        if (token != WORD) { FAIL("expected a name"); return; }
        if (typeWord() != NO_TYPE || findClass() >= 0) { FAIL_WITH("'%s' is a reserved name", word); return; }
        uint16_t name = addName();
        next();

        if (token == '(') { functionBody(name); return; }
        if (type == VOID_T) { FAIL("a variable cannot be void"); return; }

        uint8_t actual = type;

        if (accept('=')) {
            if (token == '{' && (type & ARRAY)) arrayLiteral(type & ~ARRAY);
            else if (token == '{' && type == IMAGE_T) imageLiteral();
            else {
                uint8_t value = expression();
                if (type == VAR_T) {
                    if (value == VOID_T) FAIL("this function returns no value");
                    actual = value;
                } else convert(value, type, 0);
            }
        } else if (type == VAR_T || constant) { FAIL("expected ="); return; }
        else if (isReference(type)) emit(PUSH_EMPTY);
        else emitPush(0);

        declare(name, actual, constant);
        if (failed) return;
        storeSymbol(symbols.items[symbols.count - 1]);
        if (!accept(',')) break;
    }
    expect(';', PSTR("expected ;"));
}

// Na stosie: nic (zmienna) albo tablica i indeks (symbol == nullptr).
void MiniCS::finishAssignment(uint8_t type, const Symbol* symbol) {
    uint8_t op = token;
    uint8_t operation = assignOperator;

    if (op == INCREMENT || op == DECREMENT) operation = op == INCREMENT ? '+' : '-';
    else if (op != '=' && op != ASSIGN_OP) { FAIL("expected an assignment"); return; }

    if (op != '=') {
        if (symbol) loadSymbol(*symbol);
        else { emit(DUP2); emit(LOAD_ELEMENT); }
    }

    next();
    uint8_t value;
    if (op == INCREMENT || op == DECREMENT) { emitPush(1); value = INT_T; }
    else value = expression();

    if (op != '=') value = binary(operation, type, value);
    if (op != '=' && type == CHAR_T && value == INT_T) { emit(TO_BYTE); emit(0); }
    else convert(value, type, 0);

    if (symbol) storeSymbol(*symbol);
    else emit(STORE_ELEMENT);
}

void MiniCS::variableStatement(int index) {
    Symbol s = symbols.items[index];
    next();

    if (token != '[' && token != '.') {
        if (s.constant) { FAIL("cannot change a const"); return; }
        finishAssignment(s.type, &s);
        return;
    }

    if (token == '[' && (s.type & ARRAY)) {
        next();
        loadSymbol(s);
        convert(expression(), INT_T, 0);
        expect(']', PSTR("expected ]"));
        finishAssignment(s.type & ~ARRAY, nullptr);
        return;
    }

    if (token == '[' && s.type == STRING_T) FAIL("strings cannot be modified");
    else FAIL("this expression does nothing");
}

void MiniCS::simpleStatement() {
    if (token == INCREMENT || token == DECREMENT) { unary(); emit(POP); return; }
    if (token != WORD) { FAIL("expected a statement"); return; }

    int index = findSymbol();
    if (index >= 0) { variableStatement(index); return; }

    if (findFunction() < 0 && findClass() < 0) { FAIL_WITH("unknown name '%s'", word); return; }
    if (wordExpression() != VOID_T) emit(POP);
}

void MiniCS::statement() {
    if (!checkDepth()) return;

    if (lines.count == 0 || lines.items[lines.count - 1].line != line) {
        LineMark mark = {(uint16_t)code.count, line};
        if (!lines.push(mark)) { FAIL("out of memory"); return; }
    }

    if (token == '{') { block(); return; }
    if (accept(';')) return;

    if (token == WORD) {
        if (IS("if")) { ifStatement(); return; }
        if (IS("while")) { whileStatement(); return; }
        if (IS("for")) { forStatement(); return; }
        if (IS("do")) { doStatement(); return; }

        if (IS("break") || IS("continue")) {
            if (!loopDepth) { FAIL("break and continue need a loop"); return; }
            uint16_t& chain = IS("break") ? breakChain : continueChain;
            next();
            chain = emitJump(JUMP, chain);
            expect(';', PSTR("expected ;"));
            return;
        }

        if (IS("return")) {
            next();
            if (!inFunction) emit(HALT);
            else if (functionResult == VOID_T) emit(RETURN);
            else {
                convert(expression(), functionResult, 0);
                emit(RETURN_VALUE);
            }
            expect(';', PSTR("expected ;"));
            return;
        }

        if (IS("using")) { FAIL("using must be at the top of the file"); return; }

        if (IS("class") || IS("struct") || IS("namespace") || IS("enum") || IS("interface") ||
            IS("switch") || IS("foreach") || IS("try") || IS("throw") || IS("long") || IS("uint") ||
            IS("short") || IS("decimal") || IS("object") || IS("async") || IS("goto")) {
            FAIL_WITH("'%s' is not supported", word);
            return;
        }

        bool constant = false;
        while (IS("static") || IS("const") || IS("readonly") || IS("public") || IS("private")) {
            constant = constant || IS("const") || IS("readonly");
            next();
        }

        if (typeWord() != NO_TYPE) {
            declaration(constant);
            return;
        }
    }

    simpleStatement();
    expect(';', PSTR("expected ;"));
}

bool MiniCS::compile() {
    char here;
    stackBase = &here;

    for (int pass = 0; pass < 2 && !failed; pass++) {
        if (!host.rewindSource()) { FAIL("cannot read the program"); break; }
        line = 1;
        usedModules = 0;
        pendingDot = false;
        readChar();
        if (ch == 0xEF) { readChar(); readChar(); readChar(); }   // UTF-8 BOM
        next();
        usings();

        if (pass == 0) scanFunctions();
        else while (!failed && token != END) statement();
    }

    strcpy(word, "Main");
    int entry = failed ? -1 : findFunction();
    if (entry >= 0) {
        if (functions.items[entry].argc) FAIL("Main cannot have parameters");
        emit(CALL);
        emit(entry);
    }
    emit(HALT);

    names.clear();
    symbols.clear();
    literal.clear();
    if (failed) return false;

    code.trim();
    lines.trim();
    constants.trim();

    stack = (Value*)calloc(STACK_SIZE, sizeof(Value));
    globals = (Value*)calloc(slotPeak ? slotPeak : 1, sizeof(Value));
    if (!stack || !globals) FAIL("out of memory");
    return !failed;
}

// --------------------------------------------------
// PAMIEC PROGRAMU
// --------------------------------------------------

size_t MiniCS::elementSize(uint8_t type) {
    type &= ~ARRAY;
    if (type == STRING_T) return sizeof(void*);
    return type == INT_T || type == FLOAT_T ? 4 : 1;
}

MiniCS::Object* MiniCS::newObject(uint8_t type, uint32_t length, size_t bytes) {
    size_t total = offsetof(Object, data) + (bytes ? bytes : 1);
    bool running = stack != nullptr;

    if (running && allocated + total > collectAt) collect();
    if (running && host.freeMemory() < total + MINICS_RESERVE) collect();

    Object* o = host.freeMemory() < total + MINICS_RESERVE ? nullptr : (Object*)malloc(total);
    if (!o) {
        if (running) RUNTIME("out of memory"); else FAIL("out of memory");
        return nullptr;
    }

    memset(o, 0, total);
    o->type = type;
    o->length = length;
    o->next = objects;
    objects = o;
    allocated += total;
    return o;
}

void MiniCS::collect() {
    auto mark = [](Object* o) {
        if (!o || o->marked) return;
        o->marked = true;
        if (o->type == (ARRAY | STRING_T)) {
            Object** items = (Object**)o->data;
            for (uint32_t i = 0; i < o->length; i++) if (items[i]) items[i]->marked = true;
        }
    };

    for (int i = 0; i < sp; i++) if (stack[i].reference) mark(stack[i].o);
    for (int i = 0; i < slotPeak; i++) if (globals[i].reference) mark(globals[i].o);
    for (size_t i = 0; i < constants.count; i++) mark(constants.items[i]);

    allocated = 0;
    Object** link = &objects;
    while (*link) {
        Object* o = *link;
        if (!o->marked) { *link = o->next; free(o); continue; }
        o->marked = false;
        size_t bytes = o->type == STRING_T ? o->length + 1 : o->type == IMAGE_T ? o->length : o->length * elementSize(o->type);
        allocated += offsetof(Object, data) + (bytes ? bytes : 1);
        link = &o->next;
    }
    collectAt = allocated + allocated / 2 + 1024;
}

void MiniCS::freeObjects() {
    while (objects) {
        Object* following = objects->next;
        free(objects);
        objects = following;
    }
}

// --------------------------------------------------
// MASZYNA WIRTUALNA
// --------------------------------------------------

void MiniCS::runtimeFail(const char* message) {
    if (failed) return;
    line = 0;
    for (size_t i = 0; i < lines.count && lines.items[i].pc <= instruction; i++) line = lines.items[i].line;
    fail(message);
}

void MiniCS::push(int32_t value) {
    stack[sp].i = value;
    stack[sp++].reference = false;
}

void MiniCS::pushFloat(float value) {
    stack[sp].f = value;
    stack[sp++].reference = false;
}

void MiniCS::pushObject(Object* object) {
    stack[sp].o = object;
    stack[sp++].reference = true;
}

MiniCS::Object* MiniCS::makeText(const char* text, size_t length) {
    Object* o = newObject(STRING_T, length, length + 1);
    if (o && length) memcpy(o->data, text, length);
    return o;
}

void MiniCS::valueToText(uint8_t type, Value& value) {
    char text[24];
    if (type == BOOL_T) strcpy(text, value.i ? "True" : "False");
    else if (type == CHAR_T) { text[0] = (char)value.i; text[1] = '\0'; }
    else if (type == FLOAT_T) snprintf(text, sizeof(text), "%.7g", (double)value.f);
    else snprintf(text, sizeof(text), "%ld", (long)value.i);

    Object* o = makeText(text, type == CHAR_T ? 1 : strlen(text));
    if (o) { value.o = o; value.reference = true; }
}

void MiniCS::loadElement() {
    Object* o = stack[sp - 2].o;
    int32_t index = stack[sp - 1].i;
    if (!o || index < 0 || (uint32_t)index >= o->length) { RUNTIME("index is outside the array"); return; }

    sp -= 2;
    if (o->type == (ARRAY | STRING_T)) pushObject(((Object**)o->data)[index]);
    else if (o->type != STRING_T && elementSize(o->type) == 4) {
        int32_t bits;
        memcpy(&bits, o->data + index * 4, 4);
        push(bits);
    } else push(o->data[index]);
}

void MiniCS::setElement(Object* o, uint32_t index, const Value& value) {
    if (o->type == (ARRAY | STRING_T)) ((Object**)o->data)[index] = value.o;
    else if (elementSize(o->type) == 4) memcpy(o->data + index * 4, &value.i, 4);
    else o->data[index] = (uint8_t)value.i;
}

void MiniCS::storeElement() {
    Object* o = stack[sp - 3].o;
    int32_t index = stack[sp - 2].i;
    if (!o || index < 0 || (uint32_t)index >= o->length) { RUNTIME("index is outside the array"); return; }
    setElement(o, index, stack[sp - 1]);
    sp -= 3;
}

MiniCS::Status MiniCS::run(int maxInstructions) {
    if (failed) return FAILED;
    if (finished) return DONE;

    if (sleeping) {
        if ((int32_t)(host.now() - wakeAt) < 0) return WAITING;
        sleeping = false;
    }

    yielding = false;
    while (maxInstructions-- > 0 && !failed && !finished && !yielding) {
        if (sp > STACK_SIZE - 3) { RUNTIME("stack overflow"); break; }
        instruction = pc;
        execute(code.items[pc++]);
    }

    return failed ? FAILED : finished ? DONE : yielding ? WAITING : RUNNING;
}

void MiniCS::execute(uint8_t op) {
    const uint8_t* c = code.items + pc;
    Value* top = stack + sp - 1;
    Value* under = top - 1;
    #define WORD16(at) ((uint16_t)(c[at] | (c[(at) + 1] << 8)))
    #define INT_OP(expression) { uint32_t a = (uint32_t)under->i, b = (uint32_t)top->i; (void)a; (void)b; under->i = (int32_t)(expression); sp--; break; }
    #define FLOAT_OP(expression) { float a = under->f, b = top->f; under->f = (expression); sp--; break; }
    #define FLOAT_TEST(expression) { float a = under->f, b = top->f; under->i = (expression); sp--; break; }

    switch (op) {
        case PUSH8: push((int8_t)c[0]); pc += 1; break;
        case PUSH16: push((int16_t)WORD16(0)); pc += 2; break;
        case PUSH32: case PUSH_FLOAT: push((int32_t)(WORD16(0) | ((uint32_t)WORD16(2) << 16))); pc += 4; break;
        case PUSH_CONST: pushObject(constants.items[WORD16(0)]); pc += 2; break;
        case PUSH_EMPTY: pushObject(nullptr); break;
        case LOAD_GLOBAL: stack[sp++] = globals[c[0]]; pc++; break;
        case STORE_GLOBAL: globals[c[0]] = stack[--sp]; pc++; break;
        case LOAD_LOCAL: stack[sp++] = stack[base + c[0]]; pc++; break;
        case STORE_LOCAL: stack[base + c[0]] = stack[--sp]; pc++; break;
        case DUP: stack[sp++] = *top; break;
        case DUP2: stack[sp++] = *under; stack[sp++] = *top; break;
        case POP: sp--; break;

        case ADD_I: INT_OP(a + b)
        case SUB_I: INT_OP(a - b)
        case MUL_I: INT_OP(a * b)
        case AND_I: INT_OP(a & b)
        case OR_I: INT_OP(a | b)
        case XOR_I: INT_OP(a ^ b)
        case SHL_I: INT_OP(a << (b & 31))
        case SHR_I: INT_OP((int32_t)a >> (b & 31))
        case DIV_I: case MOD_I:
            if (top->i == 0) { RUNTIME("division by zero"); break; }
            if (top->i == -1) under->i = op == DIV_I ? (int32_t)(0u - (uint32_t)under->i) : 0;
            else under->i = op == DIV_I ? under->i / top->i : under->i % top->i;
            sp--;
            break;
        case NEG_I: top->i = (int32_t)(0u - (uint32_t)top->i); break;
        case INV_I: top->i = ~top->i; break;

        case ADD_F: FLOAT_OP(a + b)
        case SUB_F: FLOAT_OP(a - b)
        case MUL_F: FLOAT_OP(a * b)
        case DIV_F: FLOAT_OP(a / b)
        case MOD_F: FLOAT_OP(fmodf(a, b))
        case NEG_F: top->f = -top->f; break;

        case LT_I: INT_OP((int32_t)a < (int32_t)b)
        case LE_I: INT_OP((int32_t)a <= (int32_t)b)
        case GT_I: INT_OP((int32_t)a > (int32_t)b)
        case GE_I: INT_OP((int32_t)a >= (int32_t)b)
        case EQ_I: INT_OP(a == b)
        case NE_I: INT_OP(a != b)
        case LT_F: FLOAT_TEST(a < b)
        case LE_F: FLOAT_TEST(a <= b)
        case GT_F: FLOAT_TEST(a > b)
        case GE_F: FLOAT_TEST(a >= b)
        case EQ_F: FLOAT_TEST(a == b)
        case NE_F: FLOAT_TEST(a != b)

        case EQ_S: case NE_S: {
            Object* a = under->o;
            Object* b = top->o;
            uint32_t length = a ? a->length : 0;
            bool same = length == (b ? b->length : 0) && (length == 0 || memcmp(a->data, b->data, length) == 0);
            sp -= 2;
            push(same == (op == EQ_S));
            break;
        }
        case NOT: top->i = !top->i; break;

        case INT_TO_FLOAT: { Value& v = top[-(int)c[0]]; v.f = (float)v.i; pc++; break; }
        case FLOAT_TO_INT: top->i = top->f > -2147483648.0f && top->f < 2147483648.0f ? (int32_t)top->f : 0; break;
        case TO_BYTE: top[-(int)c[0]].i &= 0xFF; pc++; break;
        case TO_TEXT: valueToText(c[0], top[-(int)c[1]]); pc += 2; break;
        case FORMAT: {
            char text[60];
            snprintf(text, sizeof(text), "%.*f", c[0], (double)top->f);
            Object* o = makeText(text, strlen(text));
            if (o) { top->o = o; top->reference = true; }
            pc++;
            break;
        }
        case CONCAT: {
            uint32_t a = under->o ? under->o->length : 0, b = top->o ? top->o->length : 0;
            if (a + b > 4096) { RUNTIME("text is too long"); break; }
            if (b == 0) { sp--; break; }
            if (a == 0) { *under = *top; sp--; break; }
            Object* o = newObject(STRING_T, a + b, a + b + 1);
            if (!o) break;
            memcpy(o->data, under->o->data, a);
            memcpy(o->data + a, top->o->data, b);
            under->o = o;
            sp--;
            break;
        }

        case JUMP: pc = WORD16(0); break;
        case JUMP_FALSE: pc = top->i ? pc + 2 : WORD16(0); sp--; break;
        case JUMP_FALSE_KEEP: if (top->i) { sp--; pc += 2; } else pc = WORD16(0); break;
        case JUMP_TRUE_KEEP: if (!top->i) { sp--; pc += 2; } else pc = WORD16(0); break;

        case CALL: {
            const Function& f = functions.items[c[0]];
            if (frameCount >= FRAME_COUNT) { RUNTIME("too many nested calls"); break; }
            frames[frameCount].pc = pc + 1;
            frames[frameCount++].base = base;
            base = sp - f.argc;
            pc = f.address;
            break;
        }
        case ENTER:
            if (sp + c[0] > STACK_SIZE - 8) { RUNTIME("stack overflow"); break; }
            for (int i = c[0]; i > 0; i--) push(0);
            pc++;
            break;
        case RETURN: case RETURN_VALUE: {
            Value result = {};
            if (op == RETURN_VALUE) result = *top;
            sp = base;
            pc = frames[--frameCount].pc;
            base = frames[frameCount].base;
            if (op == RETURN_VALUE) stack[sp++] = result;
            break;
        }
        case NO_RETURN: RUNTIME("function ended without return"); break;

        case NEW_ARRAY: {
            int32_t length = top->i;
            if (length < 0 || length > 8192) { RUNTIME("invalid array size"); break; }
            Object* o = newObject(c[0] | ARRAY, length, length * elementSize(c[0]));
            if (o) { top->o = o; top->reference = true; }
            pc++;
            break;
        }
        case CLONE_CONST: {
            Object* source = constants.items[WORD16(0)];
            size_t bytes = source->length * elementSize(source->type);
            Object* o = newObject(source->type, source->length, bytes);
            if (o) { memcpy(o->data, source->data, bytes); pushObject(o); }
            pc += 2;
            break;
        }
        case TAKE_CONST:
            pushObject(constants.items[WORD16(0)]);
            constants.items[WORD16(0)] = nullptr;
            pc += 2;
            break;
        case INIT_ELEMENT: setElement(under->o, WORD16(0), *top); sp--; pc += 2; break;
        case LOAD_ELEMENT: loadElement(); break;
        case STORE_ELEMENT: storeElement(); break;
        case LENGTH: { int32_t length = top->o ? top->o->length : 0; sp--; push(length); break; }

        case NATIVE: {
            int argc = c[1] & 0x0F;
            uint8_t flags = c[1];
            Value* args = stack + sp - argc;
            pc += 2;
            native(c[0], args, flags);
            if (failed || pc == instruction) break;     // ReadLine czeka na dane
            if (flags & 0x80) {
                Value result = stack[sp];
                sp -= argc;
                stack[sp++] = result;
            } else sp -= argc;
            break;
        }
        case HALT: finished = true; break;
        default: RUNTIME("damaged program");
    }
}

// Argumenty leza na stosie az do konca, wiec sa bezpieczne przed sprzataniem pamieci.
// Wynik trafia tuz nad nie, do stack[sp].
void MiniCS::native(uint8_t id, Value* a, int flags) {
    bool floating = flags & 0x40;
    auto text = [](const Value& v) { return v.o ? (const char*)v.o->data : ""; };
    auto length = [](const Value& v) { return v.o ? (int32_t)v.o->length : 0; };
    auto give = [this](int32_t value) { stack[sp].i = value; stack[sp].reference = false; };
    auto giveFloat = [this](float value) { stack[sp].f = value; stack[sp].reference = false; };
    auto giveObject = [this](Object* o) { stack[sp].o = o; stack[sp].reference = true; };

    switch (id) {
        case CONSOLE_WRITE: case CONSOLE_LINE: case CONSOLE_EMPTY_LINE:
            if (id != CONSOLE_EMPTY_LINE) host.consoleWrite(text(a[0]), length(a[0]));
            if (id != CONSOLE_WRITE) host.consoleWrite("\r\n", 2);
            break;

        case MATH_ABS: if (floating) giveFloat(fabsf(a[0].f)); else give(a[0].i < 0 ? (int32_t)(0u - (uint32_t)a[0].i) : a[0].i); break;
        case MATH_MIN: if (floating) giveFloat(a[0].f < a[1].f ? a[0].f : a[1].f); else give(a[0].i < a[1].i ? a[0].i : a[1].i); break;
        case MATH_MAX: if (floating) giveFloat(a[0].f > a[1].f ? a[0].f : a[1].f); else give(a[0].i > a[1].i ? a[0].i : a[1].i); break;
        case MATH_CLAMP:
            if (floating) giveFloat(a[0].f < a[1].f ? a[1].f : a[0].f > a[2].f ? a[2].f : a[0].f);
            else give(a[0].i < a[1].i ? a[1].i : a[0].i > a[2].i ? a[2].i : a[0].i);
            break;
        case MATH_SQRT: giveFloat(sqrtf(a[0].f)); break;
        case MATH_SIN: giveFloat(sinf(a[0].f)); break;
        case MATH_COS: giveFloat(cosf(a[0].f)); break;
        case MATH_ATAN2: giveFloat(atan2f(a[0].f, a[1].f)); break;
        case MATH_POW: giveFloat(powf(a[0].f, a[1].f)); break;
        case MATH_FLOOR: giveFloat(floorf(a[0].f)); break;
        case MATH_CEILING: giveFloat(ceilf(a[0].f)); break;
        case MATH_ROUND: giveFloat(rintf(a[0].f)); break;
        case MATH_PI: giveFloat(3.14159265f); break;

        case RANDOM_MAX: case RANDOM_RANGE: {
            int32_t low = id == RANDOM_MAX ? 0 : a[0].i;
            int32_t high = id == RANDOM_MAX ? a[0].i : a[1].i;
            if (high < low) { RUNTIME("Random.Next: max is below min"); break; }
            give(high == low ? low : host.randomNumber(low, high));
            break;
        }
        case THREAD_SLEEP:
            sleeping = yielding = true;
            wakeAt = host.now() + (a[0].i > 0 ? a[0].i : 0);
            break;
        case TICK_COUNT: give((int32_t)host.now()); break;

        case DISPLAY_CLEAR: host.clear(); break;
        case DISPLAY_SHOW: host.show(); yielding = true; break;
        case DISPLAY_COLOR: host.setColor(a[0].i); break;
        case DISPLAY_PIXEL: host.pixel(a[0].i, a[1].i); break;
        case DISPLAY_LINE: host.line(a[0].i, a[1].i, a[2].i, a[3].i); break;
        case DISPLAY_RECT: case DISPLAY_FILL_RECT: host.rect(a[0].i, a[1].i, a[2].i, a[3].i, id == DISPLAY_FILL_RECT); break;
        case DISPLAY_CIRCLE: case DISPLAY_FILL_CIRCLE: host.circle(a[0].i, a[1].i, a[2].i, id == DISPLAY_FILL_CIRCLE); break;
        case DISPLAY_TEXT: host.text(a[0].i, a[1].i, text(a[2]), 1); break;
        case DISPLAY_TEXT_SIZE: host.text(a[0].i, a[1].i, text(a[2]), a[3].i); break;
        case DISPLAY_WIDTH: give(128); break;
        case DISPLAY_HEIGHT: give(64); break;

        case IMAGES_DRAW:
            if (!a[2].o) { RUNTIME("Image is empty"); break; }
            host.image(a[0].i, a[1].i, a[2].o->width, a[2].o->height, a[2].o->data);
            break;
        case IMAGES_DRAW_BYTES: {
            int32_t w = a[2].i, h = a[3].i;
            if (w < 1 || w > 128 || h < 1 || h > 64) { RUNTIME("image can be at most 128x64"); break; }
            if (length(a[4]) < (w + 7) / 8 * h) { RUNTIME("image array is too short"); break; }
            host.image(a[0].i, a[1].i, w, h, a[4].o->data);
            break;
        }

        case SERIAL_WRITE: case SERIAL_LINE: case SERIAL_EMPTY_LINE:
            if (id != SERIAL_EMPTY_LINE) host.serialWrite(text(a[0]), length(a[0]));
            if (id != SERIAL_WRITE) host.serialWrite("\r\n", 2);
            break;
        case SERIAL_AVAILABLE: give(host.serialAvailable()); break;
        case SERIAL_READ: give(host.serialRead()); break;
        case SERIAL_READ_LINE:
            for (;;) {
                int c = host.serialRead();
                if (c < 0) { pc = instruction; yielding = true; return; }
                if (c == '\n') break;
                if (c != '\r' && inputLength < sizeof(inputLine)) inputLine[inputLength++] = (char)c;
            }
            giveObject(makeText(inputLine, inputLength));
            inputLength = 0;
            break;

        case INPUT_OK: case INPUT_UP: case INPUT_DOWN: case INPUT_LEFT: case INPUT_RIGHT:
            give(host.button(id - INPUT_OK, false));
            break;
        case INPUT_OK_P: case INPUT_UP_P: case INPUT_DOWN_P: case INPUT_LEFT_P: case INPUT_RIGHT_P:
            give(host.button(id - INPUT_OK_P, true));
            break;

        case INPUT_USE: case INPUT_RELEASE: host.captureInput(id == INPUT_USE); break;

        case SOUND_BEEP: host.beep(a[0].i, a[1].i); break;
        case SOUND_STOP: host.beep(0, 0); break;

        case UI_EXIT: case UI_HOME: case UI_GAMES: case UI_APPS: case UI_SETTINGS:
            host.leaveTo((MiniCSHost::Screen)(MiniCSHost::SCREEN_EXIT + (id - UI_EXIT)));
            finished = true;
            break;
        case UI_LOCK: case UI_UNLOCK: host.lockInterface(id == UI_LOCK); break;
        case UI_IS_LOCKED: give(host.interfaceLocked()); break;
        case UI_TOP_BAR: host.topBar(text(a[0])); break;
        case UI_MESSAGE: host.message(text(a[0])); break;

        case STRING_SUB: case STRING_SUB_LEN: {
            int32_t size = length(a[0]), start = a[1].i;
            int32_t count = id == STRING_SUB ? size - start : a[2].i;
            if (start < 0 || start > size || count < 0 || count > size - start) { RUNTIME("Substring is outside the text"); break; }
            Object* o = newObject(STRING_T, count, count + 1);
            if (o) memcpy(o->data, text(a[0]) + start, count);
            giveObject(o);
            break;
        }
        case STRING_INDEX: case STRING_CONTAINS: {
            const char* found = strstr(text(a[0]), text(a[1]));
            if (id == STRING_CONTAINS) give(found != nullptr);
            else give(found ? (int32_t)(found - text(a[0])) : -1);
            break;
        }
        case STRING_UPPER: case STRING_LOWER: {
            Object* o = makeText(text(a[0]), length(a[0]));
            for (uint32_t i = 0; o && i < o->length; i++) o->data[i] = id == STRING_UPPER ? toupper(o->data[i]) : tolower(o->data[i]);
            giveObject(o);
            break;
        }
        case IMAGE_WIDTH: give(a[0].o ? a[0].o->width : 0); break;
        case IMAGE_HEIGHT: give(a[0].o ? a[0].o->height : 0); break;

        case INT_PARSE: case FLOAT_PARSE: {
            char* end;
            const char* source = text(a[0]);
            if (id == INT_PARSE) give((int32_t)strtol(source, &end, 10));
            else giveFloat(strtof(source, &end));
            while (*end && isspace((uint8_t)*end)) end++;
            if (end == source || *end) RUNTIME("Parse: text is not a number");
            break;
        }
    }
}
