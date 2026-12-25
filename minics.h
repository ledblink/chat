// MiniCS - okrojony C# dla SHITBOX: kompilator jednoprzebiegowy + maszyna stosowa.
// Nie zalezy od Arduino; sprzet jest dostepny wylacznie przez MiniCSHost.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

class MiniCSHost {
public:
    virtual ~MiniCSHost() {}

    virtual int readSource() = 0;       // kolejny bajt programu albo -1
    virtual bool rewindSource() = 0;

    virtual void consoleWrite(const char* text, size_t length) = 0;
    virtual void serialWrite(const char* text, size_t length) = 0;
    virtual int serialAvailable() = 0;
    virtual int serialRead() = 0;       // -1, gdy brak danych

    virtual void clear() = 0;
    virtual void show() = 0;
    virtual void setColor(int color) = 0;
    virtual void pixel(int x, int y) = 0;
    virtual void line(int x1, int y1, int x2, int y2) = 0;
    virtual void rect(int x, int y, int w, int h, bool fill) = 0;
    virtual void circle(int x, int y, int r, bool fill) = 0;
    virtual void text(int x, int y, const char* text, int size) = 0;
    virtual void image(int x, int y, int w, int h, const uint8_t* bits) = 0;

    // 0 OK, 1 gora, 2 dol, 3 lewo, 4 prawo; pressed = nowe nacisniecie
    virtual bool button(int index, bool pressed) = 0;
    virtual void captureInput(bool capture) = 0;    // false: LEWO od razu konczy program
    // Ekran, do ktorego wraca system po zakonczeniu programu
    enum Screen : uint8_t { SCREEN_EXIT, SCREEN_HOME, SCREEN_GAMES, SCREEN_APPS, SCREEN_SETTINGS };
    virtual void leaveTo(Screen screen) = 0;
    virtual void lockInterface(bool lock) = 0;      // true: LEWO nie konczy programu
    virtual bool interfaceLocked() = 0;
    virtual void topBar(const char* title) = 0;
    virtual void message(const char* text) = 0;

    virtual void beep(int frequency, int duration) = 0;

    virtual uint32_t now() = 0;
    virtual int32_t randomNumber(int32_t low, int32_t high) = 0;
    virtual size_t freeMemory() = 0;
};

class MiniCS {
public:
    enum Module : uint8_t {
        SYSTEM = 1, DISPLAY_OUT = 2, IMAGES = 4, SERIAL_PORT = 8, INPUT_KEYS = 16, SOUND = 32,
        USER_INTERFACE = 64
    };

    enum Status : uint8_t { RUNNING, WAITING, DONE, FAILED };

    explicit MiniCS(MiniCSHost& host) : host(host) {}
    ~MiniCS();
    MiniCS(const MiniCS&) = delete;
    MiniCS& operator=(const MiniCS&) = delete;

    bool compile();
    Status run(int maxInstructions);

    uint8_t modules() const { return usedModules; }
    const char* error() const { return errorText; }
    int errorLine() const { return errorAt; }
    size_t codeSize() const { return code.count; }

private:
    // Tablica rosnaca, ktora przy braku pamieci zwraca false zamiast resetowac uklad.
    template <typename T> struct Buffer {
        T* items = nullptr;
        size_t count = 0;
        size_t capacity = 0;

        ~Buffer() { clear(); }
        void clear() { free(items); items = nullptr; count = capacity = 0; }

        bool push(const T& value) {
            if (count == capacity) {
                size_t wanted = capacity + (capacity < 16 ? 16 : capacity / 2);
                T* grown = (T*)realloc(items, wanted * sizeof(T));
                if (!grown) return false;
                items = grown;
                capacity = wanted;
            }
            items[count++] = value;
            return true;
        }

        void trim() {
            if (count == 0) { clear(); return; }
            T* smaller = (T*)realloc(items, count * sizeof(T));
            if (smaller) { items = smaller; capacity = count; }
        }
    };

    struct Object {
        Object* next;
        uint32_t length;
        uint16_t width, height;
        uint8_t type;
        bool marked;
        alignas(void*) uint8_t data[1];
    };

    struct Value {
        union { int32_t i; float f; Object* o; };
        bool reference;
    };

    struct Symbol { uint16_t name; uint8_t type, slot; bool global, constant; };
    struct Function { uint16_t name, address; uint8_t result, argc, args[8]; bool defined; };
    struct Frame { uint16_t pc; uint8_t base; };
    struct LineMark { uint16_t pc, line; };

    static const int STACK_SIZE = 160;
    static const int FRAME_COUNT = 24;
    static const int GLOBAL_COUNT = 96;

    MiniCSHost& host;
    char errorText[72] = "";
    uint16_t errorAt = 0;
    bool failed = false;
    uint8_t usedModules = 0;

    // --- program ---
    Buffer<uint8_t> code;
    Buffer<Object*> constants;
    Buffer<Function> functions;
    Buffer<LineMark> lines;
    Object* objects = nullptr;
    size_t allocated = 0;
    size_t collectAt = 2048;

    // --- kompilator ---
    Buffer<char> names;
    Buffer<Symbol> symbols;
    Buffer<char> literal;
    int ch = -1;
    bool pendingDot = false;    // kropka po liczbie, np. 5.ToString()
    uint16_t line = 1;
    uint16_t previousLine = 1;
    uint8_t token = 0;
    uint8_t assignOperator = 0;
    char word[32] = "";
    int32_t number = 0;
    float real = 0;
    bool inFunction = false;
    uint8_t functionResult = 0;
    uint8_t blockDepth = 0;
    uint8_t loopDepth = 0;
    uint16_t nextSlot = 0;
    uint16_t slotPeak = 0;
    uint16_t breakChain = 0xFFFF;
    uint16_t continueChain = 0xFFFF;
    const char* stackBase = nullptr;

    // --- maszyna ---
    Value* stack = nullptr;
    Value* globals = nullptr;
    Frame frames[FRAME_COUNT];
    uint8_t frameCount = 0;
    int sp = 0;
    int base = 0;
    uint16_t pc = 0;
    uint16_t instruction = 0;
    uint32_t wakeAt = 0;
    bool sleeping = false;
    bool yielding = false;
    bool finished = false;
    char inputLine[96];
    uint8_t inputLength = 0;

    void fail(const char* message, const char* detail = nullptr);
    void runtimeFail(const char* message);

    void readChar();
    void next();
    void readEscape(char& c);
    void readString();
    void skipInterpolated();
    bool isWord(const char* text) const;
    bool accept(uint8_t kind);
    void expect(uint8_t kind, const char* message);
    bool checkDepth();

    void emit(uint8_t value);
    void emit16(uint16_t value);
    void emitPush(int32_t value);
    uint16_t emitJump(uint8_t op, uint16_t target = 0xFFFF);
    void patch(uint16_t at);
    void patchChain(uint16_t at, uint16_t target);

    uint16_t addName();
    int findSymbol() const;
    int findFunction() const;
    int findClass() const;
    int findBuiltin(int classIndex) const;
    void declare(uint16_t name, uint8_t type, bool constant);
    void loadSymbol(const Symbol& s);
    void storeSymbol(const Symbol& s);
    void emitString(const char* text, size_t length);
    bool takeConstant(uint16_t start, int32_t& bits);

    uint8_t typeWord() const;
    uint8_t parseType();
    static bool isReference(uint8_t type);
    static bool isInteger(uint8_t type);
    void convert(uint8_t from, uint8_t to, uint8_t depth);
    void toText(uint8_t type, uint8_t depth);
    uint8_t binary(uint8_t op, uint8_t left, uint8_t right);

    void scanFunctions();
    void usings();
    void statement();
    void block();
    void simpleStatement();
    void ifStatement();
    void whileStatement();
    void doStatement();
    void forStatement();
    void closeLoop(uint16_t breaks, uint16_t continues, uint16_t continueTarget);
    void declaration(bool constant);
    void functionBody(uint16_t name);
    void variableStatement(int symbol);
    void finishAssignment(uint8_t type, const Symbol* symbol);
    uint8_t expression(int precedence = 0);
    uint8_t unary();
    uint8_t primary();
    uint8_t wordExpression();
    uint8_t newExpression();
    uint8_t interpolated();
    uint8_t postfix(uint8_t type);
    uint8_t builtin(int first, uint8_t receiver);
    uint8_t callFunction(int index);
    int arguments(uint8_t* types, int count);
    void arrayLiteral(uint8_t element);
    void imageLiteral();

    Object* newObject(uint8_t type, uint32_t length, size_t bytes);
    static size_t elementSize(uint8_t type);
    void collect();
    void freeObjects();
    void push(int32_t value);
    void pushFloat(float value);
    void pushObject(Object* object);
    Object* makeText(const char* text, size_t length);
    void valueToText(uint8_t type, Value& value);
    void execute(uint8_t op);
    void loadElement();
    void storeElement();
    void setElement(Object* array, uint32_t index, const Value& value);
    void native(uint8_t id, Value* args, int argc);
};
