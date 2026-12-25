#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <EEPROM.h>
#include <LittleFS.h>
#include <math.h>
#include <time.h>

#define BUZZER_PIN D8

#define RT_BTN D3
#define OK_BTN D4
#define DN_BTN D5
#define LT_BTN D6
#define UP_BTN D7

#define DEBOUNCE_MS 25
#define HOLD_DELAY 500
#define REPEAT_INTERVAL 220

#define CELL_SIZE 4
#define GRID_W 31
#define GRID_H 12
#define MAX_SNAKE_LENGTH (GRID_W * GRID_H)

#define START_SPEED 280
#define MIN_SPEED 100
#define SPEED_STEP 10
#define SPEED_SCORE_STEP 3

#define MAX_WIFI_NETWORKS 30
#define WIFI_VISIBLE_ITEMS 5
#define WIFI_LIST_WIDTH 18
#define WIFI_DETAIL_WIDTH 20

#define MAX_SAVED_NETWORKS 8
#define WIFI_CONNECT_TIMEOUT 20000
#define EEPROM_MAGIC 0x57494649

#define DEVICE_NAME "SHITBOX"
#define FIRMWARE_VERSION "1.0.0"

#define FILE_BROWSER_VISIBLE_ITEMS 4

Adafruit_SH1106G display(128, 64, &Wire, -1);
ESP8266WebServer server(80);

const char* homeItems[] = {
    "Games",
    "Apps",
    "Settings"
};

const char* gameItems[] = {
    "Snake"
};

const char* appItems[] = {
    "Calculator",
    "File Browser",
    "File Uploader",
    "Audio Player",
    "Clock"
};

const char* settingsItems[] = {
    "WiFi",
    "Web Server",
    "Serial Port",
    "System Info"
};

const int homeItemCount = sizeof(homeItems) / sizeof(homeItems[0]);
const int gameItemCount = sizeof(gameItems) / sizeof(gameItems[0]);
const int appsItemCount = sizeof(appItems) / sizeof(appItems[0]);
const int settingsItemCount = sizeof(settingsItems) / sizeof(settingsItems[0]);

enum MenuLocation {
    HOME,
    GAMES,
    APPS,
    SETTINGS
};

enum WifiView {
    WIFI_SCAN_LIST,
    WIFI_DETAILS,
    WIFI_SAVED_LIST,
    WIFI_PASSWORD,
    WIFI_CONFIRM_FORGET,
    WIFI_CONNECTING,
    WIFI_RESULT,
    WIFI_CONNECTED_INFO
};

enum WebMode {
    WEB_DEFAULT,
    WEB_CUSTOM
};

struct SavedNetwork {
    char ssid[33];
    char password[64];
};

struct WifiStorage {
    uint32_t magic;
    uint8_t count;
    SavedNetwork networks[MAX_SAVED_NETWORKS];
    char autoConnectSSID[33];
    char apSSID[33];
    char apPassword[64];
    uint8_t apAutoStart;
};

WifiStorage wifiStorage;

MenuLocation menuLocation = HOME;
WifiView wifiView = WIFI_SCAN_LIST;

WebMode webMode = WEB_DEFAULT;

int selected = 0;
int menuSelections[4] = {0, 0, 0, 0};
int menuScroll[4] = {0, 0, 0, 0};

bool inGame = false;
bool inCalculator = false;
bool inFileBrowser = false;
bool inFileUploader = false;
bool inAudioPlayer = false;
bool inClockApp = false;
bool inSerialPortApp = false;
bool inSerialSettings = false;
bool serialPortEnabled = false;
bool serialPortStarted = false;
uint32_t serialRxBytes = 0;
uint32_t serialTxBytes = 0;
uint32_t serialRxLines = 0;
uint32_t serialErrors = 0;
unsigned long serialLastActivity = 0;
String serialLineBuffer = "";
String serialDisplayLines[5];
int serialDisplayLineCount = 0;
time_t lastClockDisplayedTime = 0;
bool inWebServerSettings = false;
bool inSystemInfo = false;
bool inDebugWindow = false;
bool systemInfoPressActive = false;
bool systemInfoDebugOpened = false;
unsigned long systemInfoPressStart = 0;
int systemInfoScroll = 0;
int debugSelected = 0;
int debugScroll = 0;
int audioSelected = 0;
int audioScroll = 0;
String audioCurrentName = "";
File audioFile;
bool audioPlaying = false;
unsigned long audioNoteEnd = 0;
int piezoCurrentFrequency = 0;
bool piezoTestActive = false;
uint8_t piezoTestStep = 0;
unsigned long piezoTestNext = 0;
uint32_t debugLastLoopMicros = 0;
uint32_t debugMaxLoopGapMicros = 0;
unsigned long debugLastClockSampleMillis = 0;
unsigned long debugLastRefresh = 0;
time_t debugLastClockSampleEpoch = 0;
int debugClockRatePercent = 100;

bool screenDirty = true;

bool webServerEnabled = false;
bool webServerRoutesRegistered = false;
bool fileUploaderEnabled = false;
bool ntpConfigured = false;
int lastDisplayedMinute = -1;

bool fileBrowserShowingFile = false;
bool fileBrowserDeleteConfirm = false;
int fileBrowserDetailSelection = 0;
int fileBrowserDeleteSelection = 1;
String fileBrowserPath = "/user";
String fileBrowserSelectedFile = "";
size_t fileBrowserSelectedFileSize = 0;

int fileBrowserSelected = 0;
int fileBrowserScroll = 0;

int webSettingsSelected = 0;

File uploadFile;
bool uploadFailed = false;
int uploadCount = 0;
String uploadErrorMessage = "";
String uploadDestinationDirectory = "/user/web";

uint8_t calculatorDigits[2][11] = {};
bool calculatorNegative[2] = {false, false};

int calculatorOperator = 0;
int calculatorCursor = 0;

bool calculatorHasResult = false;
double calculatorResult = 0;
bool calculatorMathError = false;

const char* calculatorOperators[] = {
    "+", "-", "*", "/", "^", "SQRT(A)"
};

const int CALCULATOR_OPERATOR_COUNT =
    sizeof(calculatorOperators) / sizeof(calculatorOperators[0]);

bool paused = true;
bool gameOver = false;

bool wifiScannerOpen = false;
bool wifiScanning = false;
bool wifiScanFailed = false;
bool wifiConnecting = false;
bool wifiApStarted = false;
bool wifiApAutoStartPending = false;
unsigned long wifiApFallbackAt = 0;
bool wifiPasswordError = false;
bool wifiSaveSucceeded = false;

String wifiNetworks[MAX_WIFI_NETWORKS];
bool wifiEncrypted[MAX_WIFI_NETWORKS];

String wifiPasswordInput;
String wifiPendingSSID;
String wifiPendingPassword;
String wifiResultMessage;
String wifiForgetSSID;

WifiView wifiForgetReturnView = WIFI_SCAN_LIST;
int wifiConfirmSelection = 1;

int wifiNetworkCount = 0;
int wifiSelectedNetwork = 0;
int wifiSelected = 0;
int wifiScroll = 0;
int wifiDetailsScroll = 0;
int wifiDetailAction = 0;
int wifiConnectedSelection = 0;
int wifiSavedSelected = 0;
int wifiSavedScroll = 0;
int wifiPasswordChar = 65;

unsigned long wifiConnectStart = 0;

unsigned long welcomeStart;
unsigned long lastSnakeUpdate = 0;

const uint8_t buttons[] = {
    OK_BTN, UP_BTN, DN_BTN, LT_BTN, RT_BTN
};

bool buttonState[5] = {HIGH, HIGH, HIGH, HIGH, HIGH};
bool lastReading[5] = {HIGH, HIGH, HIGH, HIGH, HIGH};

unsigned long lastDebounce[5] = {0, 0, 0, 0, 0};
unsigned long pressStart[5] = {0, 0, 0, 0, 0};
unsigned long nextRepeat[5] = {0, 0, 0, 0, 0};

uint16_t snake[MAX_SNAKE_LENGTH];
uint16_t snakeLength = 3;

uint16_t food;

int8_t directionX = 1;
int8_t directionY = 0;

uint16_t score = 0;

// --------------------------------------------------
// GENERAL
// --------------------------------------------------

void saveSerialPortSetting() {
    File file = LittleFS.open("/serial.cfg", "w");

    if (!file) {
        serialErrors++;
        return;
    }

    file.println(serialPortEnabled ? "1" : "0");
    file.close();
}

void loadSerialPortSetting() {
    if (!LittleFS.exists("/serial.cfg")) {
        serialPortEnabled = false;
        return;
    }

    File file = LittleFS.open("/serial.cfg", "r");

    if (!file) {
        serialErrors++;
        serialPortEnabled = false;
        return;
    }

    serialPortEnabled = file.readStringUntil('\n').toInt() == 1;
    file.close();
}

void startSerialPort() {
    if (!serialPortEnabled || serialPortStarted) {
        return;
    }

    Serial.begin(115200);
    Serial.setDebugOutput(false);

    serialPortStarted = true;
    serialLastActivity = millis();
}

void stopSerialPort() {
    if (!serialPortStarted) {
        return;
    }

    Serial.flush();
    Serial.end();

    serialPortStarted = false;
}

void setSerialPortEnabled(bool enabled) {
    if (serialPortEnabled == enabled) {
        return;
    }

    serialPortEnabled = enabled;

    if (enabled) {
        startSerialPort();
    } else {
        stopSerialPort();
    }

    saveSerialPortSetting();
    screenDirty = true;
}

void appendSerialDisplayLine(const String& line) {
    for (int i = 0; i < 4; i++) {
        serialDisplayLines[i] = serialDisplayLines[i + 1];
    }

    serialDisplayLines[4] = line;

    if (serialDisplayLineCount < 5) {
        serialDisplayLineCount++;
    }
}

String serialReadPath(const String& requested) {
    String path = requested;
    if (!path.startsWith("/")) path = "/user/" + path;
    if (!path.startsWith("/user/") && path != "/user") return "";
    if (path.indexOf("..") >= 0 || path.indexOf('\\') >= 0) return "";
    return path;
}

void serialPrintFileList(const String& requestedPath) {
    String path = serialReadPath(requestedPath);
    if (path.length() == 0) {
        Serial.println("ERR: path must be inside /user");
        return;
    }
    Dir dir = LittleFS.openDir(path);
    Serial.println("NAME\\tTYPE\\tSIZE");
    while (dir.next()) {
        String name = dir.fileName();
        Serial.print(name);
        Serial.print('\\t');
        Serial.print(dir.isDirectory() ? "DIR" : "FILE");
        Serial.print('\\t');
        Serial.println((unsigned int)dir.fileSize());
    }
    Serial.println("OK");
}

struct SerialCLIArgs {
    String positional[12];
    String names[16];
    String values[16];
    bool hasValue[16];
    int positionalCount = 0;
    int optionCount = 0;
};

bool tokenizeCLI(const String& input, String tokens[], int& count, String& error) {
    count = 0;
    String token;
    char quote = 0;
    bool escape = false;
    bool started = false;
    for (unsigned int i = 0; i < input.length(); i++) {
        char c = input[i];
        if (escape) { token += c; escape = false; started = true; continue; }
        if (c == '\\' && quote != '\'') { escape = true; started = true; continue; }
        if (quote) { if (c == quote) quote = 0; else token += c; started = true; continue; }
        if (c == '\'' || c == '"') { quote = c; started = true; continue; }
        if (c == ' ' || c == '\t') {
            if (started) { if (count >= 32) { error = "too many arguments"; return false; } tokens[count++] = token; token = ""; started = false; }
            continue;
        }
        token += c; started = true;
    }
    if (escape) token += '\\';
    if (quote) { error = "unclosed quote"; return false; }
    if (started) { if (count >= 32) { error = "too many arguments"; return false; } tokens[count++] = token; }
    return true;
}

bool parseCLIArgs(String tokens[], int count, int start, SerialCLIArgs& out) {
    for (int i = start; i < count; i++) {
        String t = tokens[i];
        if (t == "--") { for (int j=i+1; j<count; j++) { if(out.positionalCount>=12)return false; out.positional[out.positionalCount++]=tokens[j]; } return true; }
        if (t.startsWith("--") && t.length()>2) {
            String name=t.substring(2), value=""; bool has=false; int eq=name.indexOf('=');
            if(eq>=0){value=name.substring(eq+1);name=name.substring(0,eq);has=true;}
            else if(i+1<count && !tokens[i+1].startsWith("-")){value=tokens[++i];has=true;}
            if(out.optionCount>=16 || name.length()==0)return false;
            out.names[out.optionCount]=name;out.values[out.optionCount]=value;out.hasValue[out.optionCount]=has;out.optionCount++;
        } else if(t.length()>1 && t[0]=='-' && t[1]!='-') {
            for(unsigned int k=1;k<t.length();k++){if(out.optionCount>=16)return false;out.names[out.optionCount]=String(t[k]);out.values[out.optionCount]="";out.hasValue[out.optionCount]=false;out.optionCount++;}
        } else { if(out.positionalCount>=12)return false;out.positional[out.positionalCount++]=t; }
    }
    return true;
}

int cliOptionIndex(const SerialCLIArgs& a,const String& n){for(int i=0;i<a.optionCount;i++)if(a.names[i]==n)return i;return -1;}
String cliOption(const SerialCLIArgs& a,const String& n,const String& fallback=""){int i=cliOptionIndex(a,n);return i>=0&&a.hasValue[i]?a.values[i]:fallback;}
bool cliHas(const SerialCLIArgs& a,const String& n){return cliOptionIndex(a,n)>=0;}

bool normalizeUserPath(const String& requested,String& result){
    result=requested;if(result.length()==0)result="/user";if(!result.startsWith("/"))result="/user/"+result;
    if((!result.startsWith("/user/")&&result!="/user")||result.indexOf("..")>=0||result.indexOf('\\')>=0)return false;
    while(result.length()>6&&result.endsWith("/"))result.remove(result.length()-1);return true;
}

void startSelfHostedWiFi(){
    if (wifiApStarted) WiFi.softAPdisconnect(true);
    if(!wifiStorage.apSSID[0])strlcpy(wifiStorage.apSSID,"SHITBOX-SETUP",sizeof(wifiStorage.apSSID));
    if(strlen(wifiStorage.apPassword)<8)strlcpy(wifiStorage.apPassword,"change-me-2137",sizeof(wifiStorage.apPassword));
    WiFi.mode(WIFI_AP_STA);wifiApStarted=WiFi.softAP(wifiStorage.apSSID,wifiStorage.apPassword);
    Serial.print(F("Hotspot: "));Serial.println(wifiApStarted?F("started"):F("failed"));
    if(wifiApStarted){Serial.print(F("SSID: "));Serial.println(wifiStorage.apSSID);Serial.print(F("Password: "));Serial.println(wifiStorage.apPassword);Serial.print(F("AP IP: "));Serial.println(WiFi.softAPIP());}
}
void stopSelfHostedWiFi(){wifiApAutoStartPending=false;WiFi.softAPdisconnect(true);wifiApStarted=false;WiFi.mode(WIFI_STA);}

void printCLIHelp(const String& topic=""){
    if(topic==""){Serial.println(F("SHITBOX CLI - command [args] [--key=value] [--key value] [-abc]"));Serial.println(F("Quotes and escapes supported: --ssid=\"My WiFi\""));Serial.println(F("Commands: help status wifi ls cat write mkdir rm uploader"));Serial.println(F("Use help wifi / help uploader for details."));}
    else if(topic=="wifi"){Serial.println(F("wifi status|scan|connect|disconnect|ap"));Serial.println(F("wifi connect --ssid=\"name\" --password=\"pass\""));Serial.println(F("wifi ap start|stop|status|auto on|off"));Serial.println(F("wifi ap config --ssid=\"SHITBOX-SETUP\" --password=\"min 8 chars\""));}
    else if(topic=="uploader"){Serial.println(F("uploader on|off|status|path <dir>"));Serial.println(F("uploader path --dir=/user/web"));}
    else if(topic=="ls")Serial.println(F("ls [path] [--path=/user] [-l]"));
    else if(topic=="write")Serial.println(F("write <path> \"text with spaces\""));
    else Serial.println(F("No detailed help for this command."));
}

void processSerialCommand(String command){
    command.trim();if(!command.length())return;
    String tokens[32],error;int count=0;if(!tokenizeCLI(command,tokens,count,error)){Serial.print(F("ERR: "));Serial.println(error);return;}
    String verb=tokens[0];verb.toLowerCase();SerialCLIArgs a;if(!parseCLIArgs(tokens,count,1,a)){Serial.println(F("ERR: invalid arguments"));return;}
    String first=a.positionalCount?a.positional[0]:"";String second=a.positionalCount>1?a.positional[1]:"";
    if(verb=="help"||verb=="?")printCLIHelp(first);
    else if(verb=="status"){
        Serial.print(F("Device: "));Serial.println(DEVICE_NAME);Serial.print(F("Firmware: "));Serial.println(FIRMWARE_VERSION);Serial.print(F("Uptime: "));Serial.println(getUptime());Serial.print(F("WiFi: "));Serial.println(getWifiStatusText());Serial.print(F("IP: "));Serial.println(getDeviceIP());Serial.print(F("Hotspot: "));Serial.println(wifiApStarted?F("ON"):F("OFF"));Serial.print(F("Heap: "));Serial.println(ESP.getFreeHeap());Serial.println(F("OK"));
    } else if(verb=="wifi"){
        String action=first;action.toLowerCase();
        if(action==""||action=="status"){
            Serial.print(F("Status: "));Serial.println(getWifiStatusText());Serial.print(F("SSID: "));Serial.println(WiFi.status()==WL_CONNECTED?WiFi.SSID():String("none"));Serial.print(F("IP: "));Serial.println(getDeviceIP());Serial.print(F("Hotspot: "));Serial.println(wifiApStarted?F("ON"):F("OFF"));if(wifiApStarted){Serial.print(F("AP SSID: "));Serial.println(wifiStorage.apSSID);Serial.print(F("AP IP: "));Serial.println(WiFi.softAPIP());}
        }else if(action=="scan"){
            Serial.println(F("Scanning..."));int n=WiFi.scanNetworks();if(n<0)Serial.println(F("ERR: scan failed"));else{for(int i=0;i<n;i++){Serial.print(WiFi.SSID(i));Serial.print(F("  "));Serial.print(WiFi.RSSI(i));Serial.print(F(" dBm  "));Serial.println(WiFi.encryptionType(i)==ENC_TYPE_NONE?F("OPEN"):F("SECURED"));}Serial.println(F("OK"));}WiFi.scanDelete();
        }else if(action=="disconnect"){WiFi.disconnect();Serial.println(F("OK: disconnected"));}
        else if(action=="connect"){
            String ssid=cliOption(a,"ssid",cliOption(a,"s"));String pass=cliOption(a,"password",cliOption(a,"p"));if(!ssid.length()&&a.positionalCount>1)ssid=second;if(!pass.length()&&a.positionalCount>2)pass=a.positional[2];if(!ssid.length())Serial.println(F("Usage: wifi connect --ssid=\"name\" --password=\"pass\""));else{beginWifiConnection(ssid,pass);Serial.print(F("Connecting to "));Serial.println(ssid);}
        }else if(action=="ap"){
            String sub=second;sub.toLowerCase();
            if(sub=="start")startSelfHostedWiFi();
            else if(sub=="stop"){stopSelfHostedWiFi();Serial.println(F("OK: hotspot stopped"));}
            else if(sub=="status"||sub==""){Serial.print(F("Hotspot: "));Serial.println(wifiApStarted?F("ON"):F("OFF"));Serial.print(F("SSID: "));Serial.println(wifiStorage.apSSID);Serial.print(F("AP IP: "));Serial.println(WiFi.softAPIP());Serial.print(F("Auto fallback: "));Serial.println(wifiStorage.apAutoStart?F("ON"):F("OFF"));}
            else if(sub=="config"){
                String ssid=cliOption(a,"ssid",cliOption(a,"s",String(wifiStorage.apSSID)));String pass=cliOption(a,"password",cliOption(a,"p"));if(ssid.length()<1||ssid.length()>32||pass.length()<8||pass.length()>63)Serial.println(F("ERR: SSID 1-32 chars; password 8-63 chars"));else{strlcpy(wifiStorage.apSSID,ssid.c_str(),sizeof(wifiStorage.apSSID));strlcpy(wifiStorage.apPassword,pass.c_str(),sizeof(wifiStorage.apPassword));saveWifiStorage();Serial.println(F("OK: AP credentials saved"));if(wifiApStarted)startSelfHostedWiFi();}
            }else if(sub=="auto"){String v=a.positionalCount>2?a.positional[2]:"off";v.toLowerCase();wifiStorage.apAutoStart=(v=="on"||v=="true"||v=="1");saveWifiStorage();Serial.println(wifiStorage.apAutoStart?F("OK: fallback ON"):F("OK: fallback OFF"));}
            else Serial.println(F("Usage: wifi ap start|stop|status|config|auto"));
        }else Serial.println(F("ERR: unknown wifi action"));
    }else if(verb=="ls"){
        String requested=cliOption(a,"path",first.length()?first:String("/user"));String path;if(!normalizeUserPath(requested,path)){Serial.println(F("ERR: path outside /user"));return;}Dir dir=LittleFS.openDir(path);Serial.println(F("NAME\tTYPE\tSIZE"));while(dir.next()){Serial.print(dir.fileName());Serial.print('\t');Serial.print(dir.isDirectory()?F("DIR"):F("FILE"));Serial.print('\t');Serial.println((unsigned int)dir.fileSize());}Serial.println(F("OK"));
    }else if(verb=="cat"||verb=="rm"||verb=="mkdir"){
        String requested=cliOption(a,"path",first),path;if(!normalizeUserPath(requested,path)||path=="/user"){Serial.println(F("ERR: invalid path"));return;}
        if(verb=="cat"){File f=LittleFS.open(path,"r");if(!f||f.isDirectory())Serial.println(F("ERR: cannot open file"));else{while(f.available())Serial.write(f.read());f.close();Serial.println();Serial.println(F("OK"));}}
        else if(verb=="rm")Serial.println(LittleFS.remove(path)?F("OK: removed"):F("ERR: remove failed"));else Serial.println(LittleFS.mkdir(path)?F("OK: directory created"):F("ERR: mkdir failed"));
    }else if(verb=="write"){
        String requested=cliOption(a,"path",first);String content=cliOption(a,"text");if(!content.length()&&a.positionalCount>1){for(int i=1;i<a.positionalCount;i++){if(i>1)content+=' ';content+=a.positional[i];}}String path;if(!normalizeUserPath(requested,path)||!content.length())Serial.println(F("Usage: write <path> \"text\""));else{File f=LittleFS.open(path,"w");if(!f)Serial.println(F("ERR: cannot create file"));else{size_t n=f.print(content);f.close();Serial.println(n==content.length()?F("OK: written"):F("ERR: write failed"));}}
    }else if(verb=="uploader"){
        String action=first;action.toLowerCase();if(action=="on"){fileUploaderEnabled=true;startWebServer();Serial.println(F("OK: uploader enabled"));}else if(action=="off"){fileUploaderEnabled=false;Serial.println(F("OK: uploader disabled"));}else if(action=="path"){
            String requested=cliOption(a,"dir",second.length()?second:String("/user/web")),path;if(!normalizeUserPath(requested,path)||!LittleFS.exists(path))Serial.println(F("ERR: directory must exist inside /user"));else{uploadDestinationDirectory=path;Serial.print(F("OK: path = "));Serial.println(path);}
        }else{Serial.print(F("Uploader: "));Serial.println(fileUploaderEnabled?F("ON"):F("OFF"));Serial.print(F("Default path: "));Serial.println(uploadDestinationDirectory);}
    }else Serial.println(F("ERR: unknown command; type help"));
}
void updateSerialPort() {
    if (!serialPortEnabled || !serialPortStarted) {
        return;
    }

    while (Serial.available() > 0) {
        char c = (char)Serial.read();

        serialRxBytes++;
        serialLastActivity = millis();

        if (c == '\r') {
            continue;
        }

        if (c == '\n') {
            appendSerialDisplayLine(serialLineBuffer);
            processSerialCommand(serialLineBuffer);
            serialLineBuffer = "";
            serialRxLines++;
            if (inSerialPortApp) screenDirty = true;
            continue;
        }

        if (c == '\b' || c == 127) {
            if (serialLineBuffer.length() > 0) {
                serialLineBuffer.remove(serialLineBuffer.length() - 1);
            }

            continue;
        }

        if ((uint8_t)c >= 32 && (uint8_t)c <= 126) {
            if (serialLineBuffer.length() < 180) {
                serialLineBuffer += c;
            } else {
                serialErrors++;
            }
        }
    }
}

void sendSerialPing() {
    if (!serialPortEnabled || !serialPortStarted) {
        return;
    }

    const char* message = "SHITBOX PING\r\n";

    Serial.print(message);

    serialTxBytes += strlen(message);
    serialLastActivity = millis();
}

String htmlEscape(String input) {
    input.replace("&", "&amp;");
    input.replace("<", "&lt;");
    input.replace(">", "&gt;");
    input.replace("\"", "&quot;");
    input.replace("'", "&#39;");
    return input;
}

String formatBytes(size_t bytes) {
    if (bytes < 1024) {
        return String(bytes) + " B";
    }

    if (bytes < 1024 * 1024) {
        return String(bytes / 1024.0, 2) + " KB";
    }

    return String(bytes / 1048576.0, 2) + " MB";
}

String getUptime() {
    unsigned long seconds = millis() / 1000;

    unsigned long days = seconds / 86400;
    seconds %= 86400;

    unsigned long hours = seconds / 3600;
    seconds %= 3600;

    unsigned long minutes = seconds / 60;
    seconds %= 60;

    char buffer[40];

    snprintf(
        buffer,
        sizeof(buffer),
        "%lu days, %02lu:%02lu:%02lu",
        days,
        hours,
        minutes,
        seconds
    );

    return String(buffer);
}

String getWifiStatusText() {
    switch (WiFi.status()) {
        case WL_CONNECTED:
            return "Connected";

        case WL_NO_SSID_AVAIL:
            return "Network unavailable";

        case WL_CONNECT_FAILED:
            return "Connection failed";

        case WL_CONNECTION_LOST:
            return "Connection lost";

        case WL_DISCONNECTED:
            return "Disconnected";

        default:
            return "Unknown";
    }
}

String getDeviceIP() {
    if (WiFi.status() != WL_CONNECTED) {
        return "Unavailable";
    }

    return WiFi.localIP().toString();
}

String getWebAddress() {
    if (WiFi.status() != WL_CONNECTED) {
        return "WiFi not connected";
    }

    return "http://" + WiFi.localIP().toString() + "/";
}

unsigned long getSnakeSpeed() {
    int speed = START_SPEED - (score / SPEED_SCORE_STEP) * SPEED_STEP;

    if (speed < MIN_SPEED) {
        speed = MIN_SPEED;
    }

    return speed;
}

int getMenuItemCount() {
    switch (menuLocation) {
        case HOME:
            return homeItemCount;

        case GAMES:
            return gameItemCount;

        case APPS:
            return appsItemCount;

        case SETTINGS:
            return settingsItemCount;
    }

    return 0;
}

const char* getMenuItem(int index) {
    switch (menuLocation) {
        case HOME:
            return homeItems[index];

        case GAMES:
            return gameItems[index];

        case APPS:
            return appItems[index];

        case SETTINGS:
            return settingsItems[index];
    }

    return nullptr;
}

const char* getMenuTitle() {
    switch (menuLocation) {
        case HOME:
            return "Home";

        case GAMES:
            return "Games";

        case APPS:
            return "Apps";

        case SETTINGS:
            return "Settings";
    }

    return "";
}

void changeMenuLocation(MenuLocation newLocation) {
    menuSelections[menuLocation] = selected;
    menuLocation = newLocation;
    selected = menuSelections[menuLocation];

    int itemCount = getMenuItemCount();

    selected = itemCount > 0 ? constrain(selected, 0, itemCount - 1) : 0;
    menuScroll[menuLocation] = constrain(menuScroll[menuLocation], 0,
        max(0, itemCount - 5));
    screenDirty = true;
}

bool buttonTriggered(int index, bool autoRepeat = false) {
    bool reading = digitalRead(buttons[index]);
    unsigned long now = millis();

    if (reading != lastReading[index]) {
        lastDebounce[index] = now;
        lastReading[index] = reading;
    }

    if (now - lastDebounce[index] >= DEBOUNCE_MS) {
        if (reading != buttonState[index]) {
            buttonState[index] = reading;

            if (buttonState[index] == LOW) {
                pressStart[index] = now;
                nextRepeat[index] = now + HOLD_DELAY;
                return true;
            }
        }
    }

    if (autoRepeat && buttonState[index] == LOW) {
        if (now - pressStart[index] >= HOLD_DELAY &&
            (long)(now - nextRepeat[index]) >= 0) {

            nextRepeat[index] = now + REPEAT_INTERVAL;
            return true;
        }
    }

    return false;
}

void drawCenteredText(const char* text, int y, int size) {
    display.setTextSize(size);

    int16_t x1, y1;
    uint16_t w, h;

    display.getTextBounds(text, 0, y, &x1, &y1, &w, &h);

    int x = (128 - w) / 2;

    display.setCursor(x, y);
    display.println(text);
}

void drawWelcome() {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);

    drawCenteredText("SHITBOX", 12, 2);
    drawCenteredText("ESP8266", 38, 1);

    display.display();
}

void drawMenuTopBar() {
    display.fillRect(1, 1, 126, 10, SH110X_WHITE);

    display.setTextSize(1);
    display.setTextColor(SH110X_BLACK);
    display.setCursor(3, 2);
    display.print(getMenuTitle());

    time_t now = time(nullptr);

    if (now > 1700000000) {
        struct tm timeInfo;
        localtime_r(&now, &timeInfo);

        char clockText[6];
        snprintf(clockText, sizeof(clockText), "%02d:%02d",
                 timeInfo.tm_hour, timeInfo.tm_min);

        display.setCursor(96, 2);
        display.print(clockText);
    } else {
        display.setCursor(96, 2);
        display.print("--:--");
    }
}

void drawMenu() {
    display.clearDisplay();
    drawMenuTopBar();

    int itemCount = getMenuItemCount();

    const int visibleItems = 5;
    if (itemCount <= 0) {
        selected = 0;
        menuScroll[menuLocation] = 0;
    } else {
        selected = constrain(selected, 0, itemCount - 1);
        menuScroll[menuLocation] = constrain(menuScroll[menuLocation], 0,
            max(0, itemCount - visibleItems));
        if (selected < menuScroll[menuLocation]) {
            menuScroll[menuLocation] = selected;
        } else if (selected >= menuScroll[menuLocation] + visibleItems) {
            menuScroll[menuLocation] = selected - visibleItems + 1;
        }
    }

    for (int i = 0; i < visibleItems; i++) {
        int index = menuScroll[menuLocation] + i;
        if (index >= itemCount) break;
        int y = 14 + i * 10;
        display.setTextColor(SH110X_WHITE);
        display.setCursor(4, y + 1);
        display.print(index == selected ? "> " : "  ");
        display.print(getMenuItem(index));
    }

    display.display();
}

void drawSystemInfo() {
    display.clearDisplay();
    drawWifiTopBar("System Info");
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    String rows[] = {
        String("Device: ") + DEVICE_NAME,
        "Platform: ESP8266",
        String("Firmware: ") + FIRMWARE_VERSION,
        String("WiFi: ") + (WiFi.status() == WL_CONNECTED ? "Connected" : "Offline"),
        String("Uptime: ") + String(millis() / 3600000UL) + "h " +
            String((millis() / 60000UL) % 60) + "m",
        String("IP: ") + (WiFi.status() == WL_CONNECTED ?
            WiFi.localIP().toString() : String("Unavailable")),
        "Hold OK 3s: Debug"
    };

    const int rowCount = sizeof(rows) / sizeof(rows[0]);
    const int visibleRows = 3;
    if (systemInfoScroll > rowCount - visibleRows) {
        systemInfoScroll = rowCount - visibleRows;
    }

    for (int i = 0; i < visibleRows; i++) {
        int index = systemInfoScroll + i;
        if (index >= rowCount) break;
        display.setCursor(3, 14 + i * 10);
        display.print(rows[index]);
    }

    display.setCursor(3, 47);
    display.print("UP/DN: Scroll");
    display.setCursor(3, 56);
    display.print("L:Back OK3s:Debug");
    display.display();
}

void drawDebugWindow() {
    display.clearDisplay();
    drawWifiTopBar("Debug");
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    uint32_t freeHeap = ESP.getFreeHeap();
    uint32_t maxBlock = ESP.getMaxFreeBlockSize();
    uint8_t fragmentation = ESP.getHeapFragmentation();

    const char* wifiStatusText = "Unknown";
    switch (WiFi.status()) {
        case WL_IDLE_STATUS: wifiStatusText = "Idle"; break;
        case WL_NO_SSID_AVAIL: wifiStatusText = "No SSID"; break;
        case WL_SCAN_COMPLETED: wifiStatusText = "Scan done"; break;
        case WL_CONNECTED: wifiStatusText = "Connected"; break;
        case WL_CONNECT_FAILED: wifiStatusText = "Failed"; break;
        case WL_CONNECTION_LOST: wifiStatusText = "Lost"; break;
        case WL_DISCONNECTED: wifiStatusText = "Disconnected"; break;
    }

    String rows[] = {
        String("Free Heap: ") + String(freeHeap) + " B",
        String("Max block: ") + String(maxBlock) + " B",
        String("Fragmentation: ") + String(fragmentation) + "%",
        String("CPU: ") + String(ESP.getCpuFreqMHz()) + " MHz",
        String("WiFi: ") + wifiStatusText,
        String("Auto Conn: ") + (wifiStorage.autoConnectSSID[0] ? "ON" : "OFF"),
        String("Connecting: ") + (wifiConnecting ? "YES" : "NO"),
        String("Loop max: ") + String(debugMaxLoopGapMicros / 1000) + " ms",
        String("Clock rate: ") + String(debugClockRatePercent) + "%",
        String("Flash: ") + String(ESP.getFlashChipRealSize() / 1024) + " KB",
        "Piezo test",
		String("UART: ") + (serialPortEnabled ? "ON" : "OFF"),
		String("UART RX: ") + String(serialRxBytes),
		String("UART TX: ") + String(serialTxBytes),
		String("UART lines: ") + String(serialRxLines),
		String("UART errors: ") + String(serialErrors)
    };

    const int rowCount = sizeof(rows) / sizeof(rows[0]);
    const int visibleRows = 3;
    if (debugScroll > rowCount - visibleRows) {
        debugScroll = rowCount - visibleRows;
    }

    for (int i = 0; i < visibleRows; i++) {
        int index = debugScroll + i;
        if (index >= rowCount) break;
        display.setCursor(3, 14 + i * 10);
        display.print(debugSelected == index ? "> " : "  ");
        display.print(rows[index]);
    }

    display.setCursor(3, 47);
    display.print("UP/DN: Scroll");
    display.setCursor(3, 56);
    display.print("OK:Select L:Back");
    display.display();
}

void drawSerialSettings() {
    display.clearDisplay();
    drawWifiTopBar("Serial Port");
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);
    display.setCursor(3, 19);
    display.print("UART0 115200 8N1");
    display.setCursor(3, 33);
    display.print(serialPortEnabled ? "> [ ON ]" : "> [ OFF ]");
    display.setCursor(3, 48);
    display.print("OK: Toggle");
    display.setCursor(3, 57);
    display.print("LEFT: Back");
    display.display();
}

void drawSerialPortApp() {
    display.clearDisplay();
    drawWifiTopBar("Serial Port");

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    if (!serialPortEnabled || !serialPortStarted) {
        display.setCursor(3, 20);
        display.print("UART0 disabled");

        display.setCursor(3, 34);
        display.print("Enable in Settings");

        display.setCursor(3, 55);
        display.print("LEFT: Back");

        display.display();
        return;
    }

    display.setCursor(3, 13);
    display.print("UART0 115200 8N1");

    for (int i = 0; i < 4; i++) {
        int index = 5 - 4 + i;

        if (index >= serialDisplayLineCount) {
            continue;
        }

        display.setCursor(2, 23 + i * 8);

        String line = serialDisplayLines[index];

        if (line.length() > 21) {
            line = line.substring(line.length() - 21);
        }

        display.print(line);
    }

    display.setCursor(2, 57);
    display.print("OK: Send PING");

    display.display();
}

String getDefaultHTML() {
    String page;
    page.reserve(6500);

    String ssid = WiFi.status() == WL_CONNECTED
        ? htmlEscape(WiFi.SSID())
        : "Not connected";

    String ip = WiFi.status() == WL_CONNECTED
        ? WiFi.localIP().toString()
        : "Unavailable";

    String gateway = WiFi.status() == WL_CONNECTED
        ? WiFi.gatewayIP().toString()
        : "Unavailable";

    String subnet = WiFi.status() == WL_CONNECTED
        ? WiFi.subnetMask().toString()
        : "Unavailable";

    String mac = WiFi.macAddress();

    String rssi = WiFi.status() == WL_CONNECTED
        ? String(WiFi.RSSI()) + " dBm"
        : "Unavailable";

    page += F(
        "<!DOCTYPE html>"
        "<html lang='en'>"
        "<head>"
        "<meta charset='UTF-8'>"
        "<meta name='viewport' content='width=device-width, initial-scale=1'>"
        "<title>SHITBOX - Device information</title>"
        "<style>"
        "body{font-family:Arial,sans-serif;background:#eee;color:#222;margin:20px;}"
        "h1{font-size:24px;margin-bottom:5px;}"
        "h2{font-size:18px;margin-top:20px;}"
        ".subtitle{color:#555;font-size:13px;}"
        ".tabs{margin-top:20px;border-bottom:1px solid #888;padding-bottom:8px;}"
        ".tabs a{margin-right:15px;color:#00e;text-decoration:underline;}"
        "table{border-collapse:collapse;width:100%;max-width:850px;background:white;}"
        "td,th{border:1px solid #aaa;padding:7px;text-align:left;}"
        "th{background:#ddd;}"
        "td:first-child{width:200px;background:#f5f5f5;}"
        "a{color:#00e;}"
        ".status{color:green;font-weight:bold;}"
        "footer{margin-top:30px;border-top:1px solid #aaa;padding-top:10px;color:#555;font-size:12px;}"
        "</style>"
        "</head>"
        "<body>"
        "<h1>SHITBOX</h1>"
        "<div class='subtitle'>ESP8266 device information page</div>"
        "<div class='status'>Device online</div>"
        "<div class='tabs'>"
        "<a href='#overview'>Overview</a>"
        "<a href='#system'>System</a>"
        "<a href='#network'>Network</a>"
        "<a href='#hardware'>Hardware</a>"
        "<a href='#runtime'>Runtime</a>"
        "</div>"
    );

    page += F("<h2 id='overview'>Overview</h2>");
    page += F(
        "<p>"
        "SHITBOX is an ESP8266-based device with an OLED display, "
        "physical controls and Wi-Fi connectivity."
        "</p>"
    );

    page += F("<h2 id='system'>System information</h2>");
    page += F("<table>");
    page += F("<tr><th>Property</th><th>Value</th></tr>");

    page += F("<tr><td>Device</td><td>");
    page += DEVICE_NAME;
    page += F("</td></tr>");

    page += F("<tr><td>Firmware</td><td>");
    page += FIRMWARE_VERSION;
    page += F("</td></tr>");

    page += F("<tr><td>Platform</td><td>");
    page += ESP.getFullVersion();
    page += F("</td></tr>");

    page += F("<tr><td>Chip ID</td><td>");
    page += String(ESP.getChipId(), HEX);
    page += F("</td></tr>");

    page += F("<tr><td>CPU frequency</td><td>");
    page += String(ESP.getCpuFreqMHz());
    page += F(" MHz</td></tr>");

    page += F("<tr><td>Flash size</td><td>");
    page += formatBytes(ESP.getFlashChipRealSize());
    page += F("</td></tr>");

    page += F("<tr><td>Flash speed</td><td>");
    page += String(ESP.getFlashChipSpeed() / 1000000.0, 1);
    page += F(" MHz</td></tr>");

    page += F("<tr><td>Free heap</td><td>");
    page += formatBytes(ESP.getFreeHeap());
    page += F("</td></tr>");

    page += F("<tr><td>Sketch size</td><td>");
    page += formatBytes(ESP.getSketchSize());
    page += F("</td></tr>");

    page += F("<tr><td>Free sketch space</td><td>");
    page += formatBytes(ESP.getFreeSketchSpace());
    page += F("</td></tr>");

    page += F("</table>");

    page += F("<h2 id='network'>Network information</h2>");
    page += F("<table>");
    page += F("<tr><th>Property</th><th>Value</th></tr>");

    page += F("<tr><td>Status</td><td>");
    page += getWifiStatusText();
    page += F("</td></tr>");

    page += F("<tr><td>SSID</td><td>");
    page += ssid;
    page += F("</td></tr>");

    page += F("<tr><td>IP address</td><td>");
    page += ip;
    page += F("</td></tr>");

    page += F("<tr><td>Gateway</td><td>");
    page += gateway;
    page += F("</td></tr>");

    page += F("<tr><td>Subnet mask</td><td>");
    page += subnet;
    page += F("</td></tr>");

    page += F("<tr><td>MAC address</td><td>");
    page += mac;
    page += F("</td></tr>");

    page += F("<tr><td>Signal strength</td><td>");
    page += rssi;
    page += F("</td></tr>");

    page += F("</table>");

    page += F("<h2 id='hardware'>Hardware</h2>");
    page += F("<table>");
    page += F("<tr><th>Component</th><th>Information</th></tr>");
    page += F("<tr><td>Microcontroller</td><td>ESP8266</td></tr>");
    page += F("<tr><td>Display</td><td>SH1106 / 128x64 OLED</td></tr>");
    page += F("<tr><td>Display interface</td><td>I2C</td></tr>");
    page += F("<tr><td>Web server</td><td>ESP8266WebServer</td></tr>");
    page += F("<tr><td>HTTP port</td><td>80</td></tr>");
    page += F("</table>");

    page += F("<h2 id='runtime'>Runtime</h2>");
    page += F("<table>");
    page += F("<tr><th>Property</th><th>Value</th></tr>");
    page += F("<tr><td>Uptime</td><td>");
    page += getUptime();
    page += F("</td></tr>");
    page += F("</table>");

    page += F(
        "<footer>"
        "SHITBOX - ESP8266 mini system<br>"
        "Generated directly by the device"
        "</footer>"
        "</body></html>"
    );

    return page;
}

// --------------------------------------------------
// WEB SERVER
// --------------------------------------------------

String getContentType(String filename) {
    filename.toLowerCase();

    if (filename.endsWith(".htm") || filename.endsWith(".html")) {
        return "text/html";
    }

    if (filename.endsWith(".css")) {
        return "text/css";
    }

    if (filename.endsWith(".js")) {
        return "application/javascript";
    }

    if (filename.endsWith(".json")) {
        return "application/json";
    }

    if (filename.endsWith(".png")) {
        return "image/png";
    }

    if (filename.endsWith(".jpg") || filename.endsWith(".jpeg")) {
        return "image/jpeg";
    }

    if (filename.endsWith(".gif")) {
        return "image/gif";
    }

    if (filename.endsWith(".svg")) {
        return "image/svg+xml";
    }

    if (filename.endsWith(".ico")) {
        return "image/x-icon";
    }

    if (filename.endsWith(".txt")) {
        return "text/plain";
    }

    if (filename.endsWith(".xml")) {
        return "text/xml";
    }

    if (filename.endsWith(".pdf")) {
        return "application/pdf";
    }

    if (filename.endsWith(".woff")) {
        return "font/woff";
    }

    if (filename.endsWith(".woff2")) {
        return "font/woff2";
    }

    if (filename.endsWith(".ttf")) {
        return "font/ttf";
    }

    return "application/octet-stream";
}

void handleDefaultPage() {
    server.send(
        200,
        "text/html; charset=utf-8",
        getDefaultHTML()
    );
}

void handleCustomFile() {
    String uri = server.uri();
    int queryPosition = uri.indexOf('?');

    if (queryPosition >= 0) {
        uri = uri.substring(0, queryPosition);
    }

    String decodedUri;
    decodedUri.reserve(uri.length());

    for (unsigned int i = 0; i < uri.length(); i++) {
        char c = uri[i];

        if (c == '%' && i + 2 < uri.length()) {
            char hex[3] = { uri[i + 1], uri[i + 2], '\0' };
            char decoded = (char)strtol(hex, nullptr, 16);

            if (decoded == '/' || decoded == '\\' || decoded == '\0' ||
                decoded < 32 || decoded == 127) {
                if (decoded == '/') {
                    decodedUri += '/';
                    i += 2;
                    continue;
                }

                server.send(400, "text/plain", "Invalid path");
                return;
            }

            decodedUri += decoded;
            i += 2;
        } else {
            if (c == '\\' || c == '\0' || c < 32 || c == 127) {
                server.send(400, "text/plain", "Invalid path");
                return;
            }

            decodedUri += c;
        }
    }

    while (decodedUri.startsWith("/")) {
        decodedUri.remove(0, 1);
    }

    if (decodedUri.startsWith("user/web/")) {
        decodedUri = decodedUri.substring(9);
    } else if (decodedUri == "user/web") {
        decodedUri = "";
    }

    String path = "/user/web";
    int segmentStart = 0;

    while (segmentStart <= decodedUri.length()) {
        int slash = decodedUri.indexOf('/', segmentStart);
        int segmentEnd = slash >= 0 ? slash : decodedUri.length();
        String segment = decodedUri.substring(segmentStart, segmentEnd);

        if (segment == "." || segment == "..") {
            server.send(400, "text/plain", "Invalid path");
            return;
        }

        if (segment.length() > 0) {
            path += "/";
            path += segment;
        }

        if (slash < 0) {
            break;
        }

        segmentStart = slash + 1;
    }

    if (path == "/user/web") {
        path += "/index.html";
    }

    if (LittleFS.exists(path)) {
        File file = LittleFS.open(path, "r");

        if (file && !file.isDirectory()) {
            server.streamFile(file, getContentType(path));
            file.close();
            return;
        }

        if (file) {
            file.close();
        }
    }

    if (LittleFS.exists(path + "/index.html")) {
        path += "/index.html";

        File file = LittleFS.open(path, "r");

        if (file) {
            server.streamFile(file, getContentType(path));
            file.close();
            return;
        }
    }

    String message;
    message += F("<!DOCTYPE html><html><head><meta charset='UTF-8'>");
    message += F("<meta name='viewport' content='width=device-width,initial-scale=1'>");
    message += F("<title>404 - SHITBOX</title></head>");
    message += F("<body style='font-family:Arial;background:#eee;padding:20px'>");
    message += F("<h1>404 - Not Found</h1>");
    message += F("<p>The requested file does not exist.</p>");
    message += F("<p>Custom website files should be placed in the user/web directory.</p>");
    message += F("<p>Default start file: <b>user/web/index.html</b></p>");
    message += F("</body></html>");

    server.send(404, "text/html; charset=utf-8", message);
}

void handleWebRequest() {
    if (webMode == WEB_DEFAULT) {
        server.send(404, "text/plain", "404 - Not Found");
        return;
    }

    handleCustomFile();
}

// --------------------------------------------------
// FILE UPLOADER
// --------------------------------------------------

String getUploaderHTML() {
    String page;

    page.reserve(2200);

    page += F(
        "<!DOCTYPE html>"
        "<html lang='en'>"
        "<head>"
        "<meta charset='UTF-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>SHITBOX File Uploader</title>"
        "<style>"
        "body{font-family:Arial,sans-serif;background:#eee;color:#222;margin:20px;}"
        "h1{font-size:24px;}"
        "input,button{font-size:16px;margin:8px 0;}"
        "button{padding:7px 14px;}"
        "fieldset{max-width:500px;background:white;border:1px solid #999;padding:15px;}"
        "p{line-height:1.4;}"
        "</style>"
        "</head>"
        "<body>"
        "<h1>SHITBOX File Uploader</h1>"
        "<p>Upload files to the device.</p>"
        "<p>Choose the destination directory. Uploads are stored in the selected folder.</p>"
        "<p>AFF format: one <code>frequency,duration</code> pair per line.</p>"
        "<p>Files with the same name will be overwritten.</p>"
        "<form id='uploadForm' method='POST' action='/upload' enctype='multipart/form-data' onsubmit=\"this.action='/upload?path='+encodeURIComponent(document.getElementById('dest').value)\">"
        "<fieldset>"
        "<legend>Destination</legend>"
        "<input id='dest' name='path' value='/user/web' required>"
        "<button type='button' onclick='browse()'>Browse folders</button>"
        "<div id='folders'></div>"
        "<legend>Select files</legend>"
        "<input type='file' name='files' multiple required>"
        "<br>"
        "<button type='submit'>Upload</button>"
        "</fieldset>"
        "</form>"
        "<p><a href='/'>Device website</a></p>"
        "<script>async function browse(){let p=document.getElementById('dest').value||'/user';let r=await fetch('/upload/dirs?path='+encodeURIComponent(p));document.getElementById('folders').innerHTML=await r.text();}</script>"
        "</body>"
        "</html>"
    );

    page.replace("value='/user/web'", String("value='") + htmlEscape(uploadDestinationDirectory) + "'");
    return page;
}

String uploaderDirectoryHTML(const String& requested) {
    String path;
    if (!normalizeUserPath(requested,path) || !LittleFS.exists(path)) path="/user";
    String html="<p><b>Current:</b> "+htmlEscape(path)+"</p><ul>";
    if(path!="/user"){int slash=path.lastIndexOf('/');String parent=slash<=5?"/user":path.substring(0,slash);html+="<li><a href='#' onclick=\"document.getElementById('dest').value='"+htmlEscape(parent)+"';return false;\">..</a></li>";}
    Dir dir=LittleFS.openDir(path);
    while(dir.next()){if(dir.isDirectory()){String name=dir.fileName();int slash=name.lastIndexOf('/');if(slash>=0)name=name.substring(slash+1);String child=path+"/"+name;html+="<li><a href='#' onclick=\"document.getElementById('dest').value='"+htmlEscape(child)+"';return false;\">"+htmlEscape(name)+"/</a></li>";}}
    html+="</ul>";return html;
}

void handleUploaderDirectories(){if(!fileUploaderEnabled){server.send(403,"text/plain","Uploader disabled");return;}server.send(200,"text/html; charset=utf-8",uploaderDirectoryHTML(server.arg("path")));}

void handleUploaderPage() {
    if (!fileUploaderEnabled) {
        server.send(403, "text/plain", "File Uploader is disabled");
        return;
    }

    server.send(
        200,
        "text/html; charset=utf-8",
        getUploaderHTML()
    );
}

void handleUploadData() {
    HTTPUpload& upload = server.upload();

    if (!fileUploaderEnabled) {
        if (upload.status == UPLOAD_FILE_START) {
            uploadFailed = true;
            uploadErrorMessage = "File Uploader is disabled";
        }

        if (uploadFile) {
            uploadFile.close();
        }

        return;
    }

    if (upload.status == UPLOAD_FILE_START) {
        if (uploadCount == 0) {
            uploadFailed = false;
            uploadErrorMessage = "";
        }

        String filename = upload.filename;

        int slash = filename.lastIndexOf('/');
        int backslash = filename.lastIndexOf('\\');

        if (backslash > slash) {
            slash = backslash;
        }

        if (slash >= 0) {
            filename = filename.substring(slash + 1);
        }

        if (filename.length() == 0 ||
            filename == "." ||
            filename == ".." ||
            filename.indexOf("..") >= 0 ||
            filename.indexOf('/') >= 0 ||
            filename.indexOf('\\') >= 0) {

            uploadFailed = true;
            uploadErrorMessage = "Invalid filename";
            return;
        }

        String lowerFilename = filename;
        lowerFilename.toLowerCase();

        String destinationDirectory;
        String requestedDirectory = server.arg("path");
        if (!normalizeUserPath(requestedDirectory.length() ? requestedDirectory : uploadDestinationDirectory, destinationDirectory) || !LittleFS.exists(destinationDirectory)) {
            uploadFailed = true;
            uploadErrorMessage = "Invalid destination directory";
            return;
        }
        String destination = destinationDirectory + "/" + filename;

        if (uploadFile) {
            uploadFile.close();
        }

        uploadFile = LittleFS.open(destination, "w");

        if (!uploadFile) {
            uploadFailed = true;
            uploadErrorMessage = "Cannot create file";
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (uploadFile) {
            size_t written = uploadFile.write(
                upload.buf,
                upload.currentSize
            );

            if (written != upload.currentSize) {
                uploadFailed = true;
                uploadErrorMessage = "Write error";
            }
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (uploadFile) {
            uploadFile.close();
            uploadCount++;
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (uploadFile) {
            uploadFile.close();
        }

        uploadFailed = true;
        uploadErrorMessage = "Upload aborted";
    }
}

void handleUploadComplete() {
    if (uploadFile) {
        uploadFile.close();
    }

    if (!fileUploaderEnabled) {
        uploadCount = 0;
        uploadFailed = false;
        uploadErrorMessage = "";
        server.send(403, "text/plain", "File Uploader is disabled");
        return;
    }

    String page;

    page += F(
        "<!DOCTYPE html><html><head>"
        "<meta charset='UTF-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Upload result</title>"
        "<style>body{font-family:Arial;background:#eee;margin:20px;}</style>"
        "</head><body>"
        "<h1>Upload result</h1>"
    );

    if (uploadFailed) {
        page += F("<p><b>Upload failed.</b></p>");
        page += F("<p>");
        page += htmlEscape(uploadErrorMessage);
        page += F("</p>");
    } else if (uploadCount > 0) {
        page += F("<p><b>Upload complete.</b></p>");
        page += F("<p>Files uploaded: ");
        page += String(uploadCount);
        page += F("</p>");
    } else {
        page += F("<p>No files uploaded.</p>");
    }

    page += F(
        "<p><a href='/upload'>Back to uploader</a></p>"
        "<p><a href='/'>Device website</a></p>"
        "</body></html>"
    );

    server.send(
        uploadFailed ? 500 : 200,
        "text/html; charset=utf-8",
        page
    );

    uploadCount = 0;
    uploadFailed = false;
    uploadErrorMessage = "";
}

void registerWebRoutes() {
    if (webServerRoutesRegistered) {
        return;
    }

    server.on("/", HTTP_GET, []() {
        if (webMode == WEB_DEFAULT) {
            handleDefaultPage();
        } else {
            handleCustomFile();
        }
    });

    server.on("/upload", HTTP_GET, handleUploaderPage);
    server.on("/upload/dirs", HTTP_GET, handleUploaderDirectories);

    server.on(
        "/upload",
        HTTP_POST,
        handleUploadComplete,
        handleUploadData
    );

    server.onNotFound(handleWebRequest);

    webServerRoutesRegistered = true;
}

void startWebServer() {
    if (webServerEnabled) {
        return;
    }

    registerWebRoutes();

    server.begin();
    webServerEnabled = true;
}

void stopWebServer() {
    if (!webServerEnabled) {
        return;
    }

    server.stop();
    webServerEnabled = false;
}

// --------------------------------------------------
// WEB SERVER OLED SETTINGS
// --------------------------------------------------

void drawWebServerSettings() {
    display.clearDisplay();
    drawWifiTopBar("Web Server");

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    display.setCursor(3, 14);
    display.print(webSettingsSelected == 0 ? "> " : "  ");
    display.print(webMode == WEB_DEFAULT ? "[x] " : "[ ] ");
    display.print("Default");

    display.setCursor(3, 25);
    display.print(webSettingsSelected == 1 ? "> " : "  ");
    display.print(webMode == WEB_CUSTOM ? "[x] " : "[ ] ");
    display.print("Custom");

    display.setCursor(3, 37);
    display.print(webSettingsSelected == 2 ? "> " : "  ");
    display.print(webServerEnabled ? "[ STOP ]" : "[ RUN ]");

    display.setCursor(3, 50);

    if (WiFi.status() == WL_CONNECTED) {
        String address = getWebAddress();

        if (address.length() > 21) {
            address = address.substring(0, 21);
        }

        display.print(address);
    } else {
        display.print("WiFi not connected");
    }

    display.display();
}

// --------------------------------------------------
// FILE BROWSER
// --------------------------------------------------

void ensureUserDirectories() {
    if (!LittleFS.exists("/user")) {
        LittleFS.mkdir("/user");
    }

    if (!LittleFS.exists("/user/web")) {
        LittleFS.mkdir("/user/web");
    }

    if (!LittleFS.exists("/user/audio")) {
        LittleFS.mkdir("/user/audio");
    }

    if (!LittleFS.exists("/user/audio/.keep")) {
        File audioKeep = LittleFS.open("/user/audio/.keep", "w");
        if (audioKeep) {
            audioKeep.println("SHITBOX AFF audio directory");
            audioKeep.close();
        }
    }

    if (!LittleFS.exists("/user/web/.keep")) {
        File file = LittleFS.open("/user/web/.keep", "w");

        if (file) {
            file.println("SHITBOX user web directory");
            file.close();
        }
    }
}

bool getFileBrowserEntry(
    int index,
    String& outputName,
    bool& outputDirectory,
    size_t& outputSize
) {
    for (int pass = 0; pass < 2; pass++) {
        Dir dir = LittleFS.openDir(fileBrowserPath);

        int current = 0;

        while (dir.next()) {
            String name = dir.fileName();

            if (name.startsWith(".")) {
                continue;
            }

            bool isDirectory = dir.isDirectory();

            if ((pass == 0 && !isDirectory) ||
                (pass == 1 && isDirectory)) {
                continue;
            }

            if (current == index) {
                outputName = name;
                outputDirectory = isDirectory;
                outputSize = dir.fileSize();
                return true;
            }

            current++;
        }

        index -= current;
    }

    return false;
}

String getFileBrowserName(int index) {
    String name;
    bool directory = false;
    size_t size = 0;

    if (getFileBrowserEntry(index, name, directory, size)) {
        return name;
    }

    return "";
}

bool isFileBrowserDirectory(int index) {
    String name;
    bool directory = false;
    size_t size = 0;

    if (getFileBrowserEntry(index, name, directory, size)) {
        return directory;
    }

    return false;
}

size_t getFileBrowserSize(int index) {
    String name;
    bool directory = false;
    size_t size = 0;

    if (getFileBrowserEntry(index, name, directory, size)) {
        return size;
    }

    return 0;
}

int getFileBrowserCount() {
    Dir dir = LittleFS.openDir(fileBrowserPath);
    int count = 0;

    while (dir.next()) {
        if (!dir.fileName().startsWith(".")) {
            count++;
        }
    }

    return count;
}

String getParentDirectory(String path) {
    if (path.length() == 0 || path == "/" || path == "/user") {
        return "/user";
    }

    int slash = path.lastIndexOf('/');

    if (slash <= 5) {
        return "/user";
    }

    return path.substring(0, slash);
}

String fitDisplayText(String value, uint8_t maxCharacters) {
    if (value.length() <= maxCharacters) {
        return value;
    }

    if (maxCharacters <= 3) {
        return value.substring(0, maxCharacters);
    }

    return value.substring(0, maxCharacters - 3) + "...";
}

bool isDeletableUserFile(const String& path) {
    if (path.startsWith("/user/web/")) {
        return true;
    }

    if (path.startsWith("/user/audio/")) {
        String lowerPath = path;
        lowerPath.toLowerCase();
        return lowerPath.endsWith(".aff");
    }

    return false;
}

void drawFileBrowser() {
    display.clearDisplay();
    drawWifiTopBar("File Browser");

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    if (fileBrowserShowingFile) {
        String name = fileBrowserSelectedFile;
        int slash = name.lastIndexOf('/');

        if (slash >= 0) {
            name = name.substring(slash + 1);
        }

        name = fitDisplayText(name, 20);

        display.setCursor(2, 15);
        display.print("File:");

        display.setCursor(2, 27);
        display.print(name);

        display.setCursor(2, 39);
        display.print("Size: ");
        display.print(formatBytes(fileBrowserSelectedFileSize));

        if (fileBrowserDeleteConfirm) {
            display.setCursor(2, 46);
            display.print("Delete this file?");

            display.setCursor(2, 56);
            display.print(fileBrowserDeleteSelection == 0 ? "> Yes" : "  Yes");
            display.setCursor(66, 56);
            display.print(fileBrowserDeleteSelection == 1 ? "> No" : "  No");
        } else {
            bool canDelete = isDeletableUserFile(fileBrowserSelectedFile);

            if (canDelete) {
                display.setCursor(2, 54);
                display.print("> Delete");
            }
        }

        display.display();
        return;
    }

    display.setCursor(2, 13);

    String shownPath = fileBrowserPath;

    if (shownPath.length() > 20) {
        shownPath = "..." + shownPath.substring(shownPath.length() - 17);
    }

    display.print(shownPath);

    int count = getFileBrowserCount();

    if (count == 0) {
        display.setCursor(3, 29);
        display.print("[empty]");
    }

    for (int i = 0; i < FILE_BROWSER_VISIBLE_ITEMS; i++) {
        int index = fileBrowserScroll + i;

        if (index >= count) {
            break;
        }

        String name;
        bool directory = false;
        size_t size = 0;

        if (!getFileBrowserEntry(index, name, directory, size)) {
            continue;
        }

        if (directory) {
            name += "/";
        }

        name = fitDisplayText(name, 18);

        display.setCursor(3, 24 + i * 9);

        display.print(index == fileBrowserSelected ? "> " : "  ");
        display.print(name);
    }

    display.display();
}

void enterFileBrowserItem() {
    int count = getFileBrowserCount();

    if (fileBrowserSelected < 0 ||
        fileBrowserSelected >= count) {
        return;
    }

    String name;
    bool directory = false;
    size_t size = 0;

    if (!getFileBrowserEntry(
        fileBrowserSelected,
        name,
        directory,
        size
    )) {
        return;
    }

    if (name.length() == 0) {
        return;
    }

    if (directory) {
        if (fileBrowserPath.endsWith("/")) {
            fileBrowserPath += name;
        } else {
            fileBrowserPath += "/" + name;
        }

        fileBrowserSelected = 0;
        fileBrowserScroll = 0;
    } else {
        fileBrowserSelectedFile = fileBrowserPath.endsWith("/")
            ? fileBrowserPath + name
            : fileBrowserPath + "/" + name;
        fileBrowserSelectedFileSize = size;
        fileBrowserShowingFile = true;
        fileBrowserDeleteConfirm = false;
        fileBrowserDetailSelection = 0;
        fileBrowserDeleteSelection = 1;
    }

    screenDirty = true;
}

// --------------------------------------------------
// FILE UPLOADER OLED APP
// --------------------------------------------------

void drawFileUploader() {
    display.clearDisplay();
    drawWifiTopBar("File Uploader");

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    display.setCursor(3, 15);
    display.print("Uploader: ");
    display.print(fileUploaderEnabled ? "[ ON ]" : "[ OFF ]");

    if (WiFi.status() == WL_CONNECTED) {
        display.setCursor(3, 28);
        display.print("IP:");
        display.setCursor(21, 28);
        display.print(WiFi.localIP().toString());

        display.setCursor(3, 40);
        display.print("Path: /upload");
    } else if (wifiApStarted) {
        display.setCursor(3, 27);
        display.print("AP:");
        display.print(wifiStorage.apSSID);
        display.setCursor(3, 39);
        display.print(WiFi.softAPIP().toString());
    } else {
        display.setCursor(3, 31);
        display.print("WiFi not connected");
    }

    display.setCursor(3, 55);
    display.print("OK: Toggle");

    display.display();
}

void openFileUploader() {
    inFileUploader = true;

    if (fileUploaderEnabled && (WiFi.status() == WL_CONNECTED || wifiApStarted)) {
        startWebServer();
    }

    screenDirty = true;
}

// --------------------------------------------------
// AUDIO PLAYER

bool isAffFile(const String& name) {
    String lower = name;
    lower.toLowerCase();
    return lower.endsWith(".aff");
}

int getAudioFileCount() {
    Dir dir = LittleFS.openDir("/user/audio");
    int count = 0;
    while (dir.next()) {
        String name = dir.fileName();
        if (!name.startsWith(".") && isAffFile(name)) count++;
    }
    return count;
}

String getAudioFileName(int index) {
    Dir dir = LittleFS.openDir("/user/audio");
    int current = 0;
    while (dir.next()) {
        String name = dir.fileName();
        if (name.startsWith(".") || !isAffFile(name)) continue;
        if (current == index) return name;
        current++;
    }
    return "";
}

void setPiezoFrequency(int frequency) {
    noTone(BUZZER_PIN);
    piezoCurrentFrequency = frequency;

    if (frequency > 0) {
        tone(BUZZER_PIN, (unsigned int)frequency);
    }
}

void stopAudioPlayback() {
    if (audioFile) audioFile.close();
    setPiezoFrequency(0);
    audioPlaying = false;
    audioNoteEnd = 0;
    audioCurrentName = "";
    screenDirty = true;
}

bool playNextAffNote() {
    while (audioFile && audioFile.available()) {
        String line = audioFile.readStringUntil('\n');
        line.trim();
        if (line.length() == 0 || line.startsWith("#")) continue;

        int comma = line.indexOf(',');
        if (comma < 0) continue;

        long frequency = line.substring(0, comma).toInt();
        long duration = line.substring(comma + 1).toInt();

        if (frequency < 0 || frequency > 5000 ||
            duration < 1 || duration > 60000) continue;

        setPiezoFrequency((int)frequency);

        audioNoteEnd = millis() + (unsigned long)duration;
        return true;
    }

    stopAudioPlayback();
    return false;
}

void startAudioPlayback(const String& filename) {
    stopAudioPlayback();
    audioFile = LittleFS.open("/user/audio/" + filename, "r");
    if (!audioFile) {
        audioCurrentName = "Open failed";
        screenDirty = true;
        return;
    }

    audioCurrentName = filename;
    audioPlaying = true;
    playNextAffNote();
    screenDirty = true;
}

void updateAudioPlayer() {
    if (audioPlaying && audioNoteEnd != 0 &&
        (long)(millis() - audioNoteEnd) >= 0) {
        setPiezoFrequency(0);
        audioNoteEnd = 0;
        playNextAffNote();
        screenDirty = true;
    }

    if (piezoTestActive && millis() >= piezoTestNext) {
        if (piezoTestStep == 0) {
            setPiezoFrequency(1000);
            piezoTestStep = 1;
            piezoTestNext = millis() + 140;
        } else if (piezoTestStep == 1) {
            setPiezoFrequency(1500);
            piezoTestStep = 2;
            piezoTestNext = millis() + 140;
        } else {
            setPiezoFrequency(0);
            piezoTestActive = false;
            piezoTestStep = 0;
            screenDirty = true;
        }
    }
}

void drawAudioPlayer() {
    display.clearDisplay();
    drawWifiTopBar("Audio Player");
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    int count = getAudioFileCount();
    if (count == 0) {
        display.setCursor(3, 22);
        display.print("No .aff files");
        display.setCursor(3, 34);
        display.print("Upload to user/audio/");
    } else {
        for (int i = 0; i < 4; i++) {
            int index = audioScroll + i;
            if (index >= count) break;
            String name = getAudioFileName(index);
            name = fitDisplayText(name, 18);
            display.setCursor(3, 16 + i * 10);
            display.print(index == audioSelected ? "> " : "  ");
            display.print(name);
        }
    }

    display.setCursor(3, 55);
    display.print("OK: Play  Left: Exit");
    display.display();
}

void openAudioPlayer() {
    inAudioPlayer = true;
    audioSelected = 0;
    audioScroll = 0;
    screenDirty = true;
}

void drawClockApp() {
    display.clearDisplay();
    drawWifiTopBar("Clock");
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    time_t now = time(nullptr);

    if (now <= 1700000000) {
        drawCenteredText("--:--:--", 25, 2);
        drawCenteredText("Waiting for NTP", 48, 1);
    } else {
        struct tm timeInfo;
        localtime_r(&now, &timeInfo);

        char clockText[9];
        snprintf(clockText, sizeof(clockText), "%02d:%02d:%02d",
                 timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);
        drawCenteredText(clockText, 21, 2);

        char dateText[11];
        snprintf(dateText, sizeof(dateText), "%02d.%02d.%04d",
                 timeInfo.tm_mday, timeInfo.tm_mon + 1,
                 timeInfo.tm_year + 1900);
        drawCenteredText(dateText, 43, 1);

        const char* weekdays[] = {
            "Niedziela", "Poniedzialek", "Wtorek", "Sroda",
            "Czwartek", "Piatek", "Sobota"
        };
        drawCenteredText(weekdays[timeInfo.tm_wday], 54, 1);
    }

    display.display();
}

// CALCULATOR
// --------------------------------------------------

double getCalculatorOperand(int operand) {
    double value = 0;

    for (int i = 0; i < 8; i++) {
        value = value * 10.0 + calculatorDigits[operand][i];
    }

    double fraction = 0;
    double place = 0.1;

    for (int i = 8; i < 11; i++) {
        fraction += calculatorDigits[operand][i] * place;
        place *= 0.1;
    }

    value += fraction;

    if (calculatorNegative[operand]) {
        value = -value;
    }

    return value;
}

void formatCalculatorOperand(int operand, char* output, size_t outputSize) {
    unsigned long whole = 0;
    unsigned int fraction = 0;

    for (int i = 0; i < 8; i++) {
        whole = whole * 10UL + calculatorDigits[operand][i];
    }

    for (int i = 8; i < 11; i++) {
        fraction = fraction * 10U + calculatorDigits[operand][i];
    }

    snprintf(
        output,
        outputSize,
        "%c%08lu.%03u",
        calculatorNegative[operand] ? '-' : ' ',
        whole,
        fraction
    );
}

void drawCalculator() {
    display.clearDisplay();
    display.fillRect(1, 1, 126, 10, SH110X_WHITE);

    display.setTextSize(1);
    display.setTextColor(SH110X_BLACK);
    display.setCursor(3, 2);
    display.print("Calculator");

    char operandA[16];
    char operandB[16];

    formatCalculatorOperand(0, operandA, sizeof(operandA));
    formatCalculatorOperand(1, operandB, sizeof(operandB));

    display.setTextColor(SH110X_WHITE);

    display.setCursor(3, 14);
    display.print("A: ");
    display.print(operandA);

    display.setCursor(3, 26);
    display.print("B: ");
    display.print(operandB);

    display.setCursor(3, 38);
    display.print("OP: ");
    display.print(calculatorOperators[calculatorOperator]);

    display.setCursor(3, 48);
    display.print("= ");

    if (calculatorHasResult) {
        if (calculatorMathError) {
            display.print("Math error");
        } else {
            char resultText[32];
            dtostrf(calculatorResult, 1, 4, resultText);

            int resultLength = strlen(resultText);

            while (resultLength > 0 && resultText[resultLength - 1] == '0') {
                resultText[--resultLength] = '\0';
            }

            if (resultLength > 0 && resultText[resultLength - 1] == '.') {
                resultText[--resultLength] = '\0';
            }

            display.print(resultText);
        }
    } else {
        display.print("OK: Calculate");
    }

    if (calculatorCursor <= 11) {
        if (calculatorCursor == 0) {
            display.drawFastHLine(21, 23, 5, SH110X_WHITE);
        } else {
            int digit = calculatorCursor - 1;

            int cursorX = digit < 8
                ? 27 + digit * 6
                : 81 + (digit - 8) * 6;

            display.drawFastHLine(cursorX, 23, 5, SH110X_WHITE);
        }
    } else if (calculatorCursor == 12) {
        display.drawFastHLine(27, 47, 42, SH110X_WHITE);
    } else {
        if (calculatorCursor == 13) {
            display.drawFastHLine(21, 35, 5, SH110X_WHITE);
        } else {
            int digit = calculatorCursor - 14;

            int cursorX = digit < 8
                ? 27 + digit * 6
                : 81 + (digit - 8) * 6;

            display.drawFastHLine(cursorX, 35, 5, SH110X_WHITE);
        }
    }

    display.setCursor(3, 56);
    display.print("L/R Move U/D Edit OK");

    display.display();
}

void calculateExpression() {
    const double MAX_RESULT = 99999999.999;
    const double DISPLAY_FACTOR = 10000.0;

    double first = getCalculatorOperand(0);
    double second = getCalculatorOperand(1);

    calculatorMathError = false;
    calculatorResult = 0;

    switch (calculatorOperator) {
        case 0:
            calculatorResult = first + second;
            break;

        case 1:
            calculatorResult = first - second;
            break;

        case 2:
            calculatorResult = first * second;
            break;

        case 3:
            if (second == 0.0) {
                calculatorMathError = true;
            } else {
                calculatorResult = first / second;
            }
            break;

        case 4:
            calculatorResult = pow(first, second);
            break;

        case 5:
            if (first < 0.0) {
                calculatorMathError = true;
            } else {
                calculatorResult = sqrt(first);
            }
            break;

        default:
            calculatorMathError = true;
            break;
    }

    if (!calculatorMathError) {
        if (isnan(calculatorResult) || isinf(calculatorResult)) {
            calculatorMathError = true;
        }
    }

    if (!calculatorMathError) {
        if (fabs(calculatorResult) > MAX_RESULT) {
            calculatorMathError = true;
        }
    }

    if (!calculatorMathError) {
        double roundedResult =
            round(calculatorResult * DISPLAY_FACTOR) / DISPLAY_FACTOR;

        if (calculatorResult != 0.0 && roundedResult == 0.0) {
            calculatorMathError = true;
        }

        if (fabs(roundedResult) > MAX_RESULT) {
            calculatorMathError = true;
        }
    }

    calculatorHasResult = true;
}

// --------------------------------------------------
// SNAKE
// --------------------------------------------------

void drawTopBar() {
    display.fillRect(1, 1, 126, 10, SH110X_WHITE);

    display.setTextSize(1);
    display.setTextColor(SH110X_BLACK);

    display.setCursor(2, 2);
    display.print("Snake");

    char scoreText[12];
    snprintf(scoreText, sizeof(scoreText), "%u", score);

    int16_t x1, y1;
    uint16_t w, h;

    display.getTextBounds(scoreText, 0, 2, &x1, &y1, &w, &h);

    display.setCursor(126 - w, 2);
    display.print(scoreText);
}

void drawSnakeGame() {
    display.clearDisplay();
    drawTopBar();

    if (paused || gameOver) {
        display.setTextColor(SH110X_WHITE);

        if (gameOver) {
            drawCenteredText("Game Over", 23, 1);
            drawCenteredText("OK - Restart", 35, 1);
            drawCenteredText("Left - Exit", 47, 1);
        } else {
            drawCenteredText("Paused", 27, 1);
            drawCenteredText("Left to exit", 41, 1);
        }

        display.display();
        return;
    }

    int foodX = food % GRID_W;
    int foodY = food / GRID_W;

    display.fillRect(
        1 + foodX * CELL_SIZE,
        13 + foodY * CELL_SIZE,
        CELL_SIZE,
        CELL_SIZE,
        SH110X_WHITE
    );

    for (int i = 0; i < snakeLength; i++) {
        int x = snake[i] % GRID_W;
        int y = snake[i] / GRID_W;

        display.fillRect(
            1 + x * CELL_SIZE,
            13 + y * CELL_SIZE,
            CELL_SIZE,
            CELL_SIZE,
            SH110X_WHITE
        );
    }

    display.display();
}

void startSnake() {
    snakeLength = 3;

    int startX = GRID_W / 2;
    int startY = GRID_H / 2;

    snake[0] = startY * GRID_W + startX;
    snake[1] = startY * GRID_W + startX - 1;
    snake[2] = startY * GRID_W + startX - 2;

    directionX = 1;
    directionY = 0;

    score = 0;
    paused = true;
    gameOver = false;

    bool occupied;

    do {
        food = random(0, MAX_SNAKE_LENGTH);
        occupied = false;

        for (int i = 0; i < snakeLength; i++) {
            if (snake[i] == food) {
                occupied = true;
                break;
            }
        }
    } while (occupied);

    lastSnakeUpdate = millis();
    screenDirty = true;
}

void changeDirection(int8_t newX, int8_t newY) {
    if (newX == -directionX && newY == -directionY) {
        return;
    }

    directionX = newX;
    directionY = newY;
}

void updateSnake() {
    int headX = snake[0] % GRID_W;
    int headY = snake[0] / GRID_W;

    int newX = headX + directionX;
    int newY = headY + directionY;

    if (newX < 0 || newX >= GRID_W ||
        newY < 0 || newY >= GRID_H) {
        gameOver = true;
        paused = true;
        screenDirty = true;
        return;
    }

    uint16_t newHead = newY * GRID_W + newX;
    bool eating = (newHead == food);

    int collisionLimit = eating ? snakeLength : snakeLength - 1;

    for (int i = 0; i < collisionLimit; i++) {
        if (snake[i] == newHead) {
            gameOver = true;
            paused = true;
            screenDirty = true;
            return;
        }
    }

    if (eating && snakeLength < MAX_SNAKE_LENGTH) {
        snakeLength++;
        score++;
    }

    for (int i = snakeLength - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }

    snake[0] = newHead;

    if (eating) {
        bool occupied;

        do {
            food = random(0, MAX_SNAKE_LENGTH);
            occupied = false;

            for (int i = 0; i < snakeLength; i++) {
                if (snake[i] == food) {
                    occupied = true;
                    break;
                }
            }
        } while (occupied);
    }

    screenDirty = true;
}

// --------------------------------------------------
// WIFI STORAGE
// --------------------------------------------------

int findSavedNetwork(const String& ssid) {
    for (int i = 0; i < wifiStorage.count; i++) {
        if (ssid == wifiStorage.networks[i].ssid) {
            return i;
        }
    }

    return -1;
}

void saveWifiStorage() {
    EEPROM.put(0, wifiStorage);
    EEPROM.commit();
}

void loadWifiStorage() {
    EEPROM.begin(sizeof(WifiStorage));
    EEPROM.get(0, wifiStorage);

    if (wifiStorage.magic != EEPROM_MAGIC ||
        wifiStorage.count > MAX_SAVED_NETWORKS) {

        memset(&wifiStorage, 0, sizeof(wifiStorage));

        wifiStorage.magic = EEPROM_MAGIC;
        wifiStorage.count = 0;
        wifiStorage.autoConnectSSID[0] = '\0';
        strlcpy(wifiStorage.apSSID, "SHITBOX-SETUP", sizeof(wifiStorage.apSSID));
        strlcpy(wifiStorage.apPassword, "change-me-2137", sizeof(wifiStorage.apPassword));
        wifiStorage.apAutoStart = 1;

        saveWifiStorage();
    } else {
        wifiStorage.autoConnectSSID[
            sizeof(wifiStorage.autoConnectSSID) - 1
        ] = '\0';

        if ((uint8_t)wifiStorage.autoConnectSSID[0] == 0xFF) wifiStorage.autoConnectSSID[0] = '\0';
        wifiStorage.apSSID[sizeof(wifiStorage.apSSID)-1] = '\0';
        wifiStorage.apPassword[sizeof(wifiStorage.apPassword)-1] = '\0';
        if (!wifiStorage.apSSID[0] || (uint8_t)wifiStorage.apSSID[0] == 0xFF) strlcpy(wifiStorage.apSSID, "SHITBOX-SETUP", sizeof(wifiStorage.apSSID));
        if (strlen(wifiStorage.apPassword)<8 || (uint8_t)wifiStorage.apPassword[0] == 0xFF) strlcpy(wifiStorage.apPassword, "change-me-2137", sizeof(wifiStorage.apPassword));
        if (wifiStorage.apAutoStart>1 || wifiStorage.apAutoStart==0xFF) wifiStorage.apAutoStart=1;
    }
}

bool saveNetwork(const String& ssid, const String& password) {
    int index = findSavedNetwork(ssid);

    if (index < 0) {
        if (wifiStorage.count >= MAX_SAVED_NETWORKS) {
            return false;
        }

        index = wifiStorage.count;
        wifiStorage.count++;
    }

    memset(&wifiStorage.networks[index], 0, sizeof(SavedNetwork));

    ssid.toCharArray(
        wifiStorage.networks[index].ssid,
        sizeof(wifiStorage.networks[index].ssid)
    );

    password.toCharArray(
        wifiStorage.networks[index].password,
        sizeof(wifiStorage.networks[index].password)
    );

    saveWifiStorage();
    return true;
}

void forgetNetwork(int index) {
    if (index < 0 || index >= wifiStorage.count) {
        return;
    }

    for (int i = index; i < wifiStorage.count - 1; i++) {
        wifiStorage.networks[i] = wifiStorage.networks[i + 1];
    }

    memset(
        &wifiStorage.networks[wifiStorage.count - 1],
        0,
        sizeof(SavedNetwork)
    );

    wifiStorage.count--;
    saveWifiStorage();
}

String truncateSSID(String ssid, int maxChars) {
    if (ssid.length() <= maxChars) {
        return ssid;
    }

    int suffixLength = 5;
    int prefixLength = maxChars - 3 - suffixLength;

    if (prefixLength < 1) {
        prefixLength = 1;
    }

    return ssid.substring(0, prefixLength) +
           "..." +
           ssid.substring(ssid.length() - suffixLength);
}

// --------------------------------------------------
// WIFI DISPLAY
// --------------------------------------------------

void drawWifiTopBar(const char* title) {
    display.fillRect(1, 1, 126, 10, SH110X_WHITE);

    display.setTextSize(1);
    display.setTextColor(SH110X_BLACK);
    display.setCursor(3, 2);
    display.print(title);
}

void drawWifiScanner() {
    display.clearDisplay();
    drawWifiTopBar("WiFi");

    if (wifiScanning) {
        display.setTextColor(SH110X_WHITE);
        drawCenteredText("Scanning...", 30, 1);
        display.display();
        return;
    }

    if (wifiScanFailed) {
        display.setTextColor(SH110X_WHITE);
        drawCenteredText("Scan failed", 30, 1);
        display.display();
        return;
    }

    int connectedIndex = WiFi.status() == WL_CONNECTED ? 2 : -1;
    int networkStart = WiFi.status() == WL_CONNECTED ? 3 : 2;
    int totalItems = networkStart + wifiNetworkCount;

    for (int i = 0; i < WIFI_VISIBLE_ITEMS; i++) {
        int itemIndex = wifiScroll + i;

        if (itemIndex >= totalItems) {
            break;
        }

        int y = 14 + i * 10;

        display.setTextColor(SH110X_WHITE);
        display.setCursor(4, y + 1);

        display.print(itemIndex == wifiSelected ? "> " : "  ");

        if (itemIndex == 0) {
            display.print("Refresh");
        } else if (itemIndex == 1) {
            display.print("Saved networks");
        } else if (itemIndex == connectedIndex) {
            display.print("Connected");
        } else {
            int networkIndex = itemIndex - networkStart;

            display.print(truncateSSID(
                wifiNetworks[networkIndex],
                WIFI_LIST_WIDTH
            ));
        }
    }

    display.display();
}

void drawWifiDetails() {
    display.clearDisplay();
    drawWifiTopBar("Network");

    String ssid = wifiNetworks[wifiSelectedNetwork];
    bool connected = WiFi.status() == WL_CONNECTED && WiFi.SSID() == ssid;

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    display.setCursor(2, 14);
    display.print("SSID:");

    display.setCursor(2, 23);
    display.print(truncateSSID(ssid, 20));

    display.setCursor(2, 34);
    display.print("Secured: ");
    display.print(wifiEncrypted[wifiSelectedNetwork] ? "true" : "false");

    display.setCursor(4, 45);
    display.print(wifiDetailAction == 0 ? "> " : "  ");
    display.print(connected ? "Disconnect" : "Connect");

    int savedIndex = findSavedNetwork(ssid);

    if (savedIndex >= 0) {
        display.setCursor(4, 55);
        display.print(wifiDetailAction == 1 ? "> " : "  ");
        display.print("Forget");
    }

    display.display();
}

void drawWifiConnectedInfo() {
    display.clearDisplay();
    drawWifiTopBar("Connected");

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    display.setCursor(2, 13);
    display.print(truncateSSID(WiFi.SSID(), 20));

    display.setCursor(2, 22);
    display.print("Signal: ");
    display.print(WiFi.RSSI());
    display.print(" dBm");

    display.setCursor(2, 31);
    display.print("IP: ");
    display.print(WiFi.localIP());

    display.setCursor(2, 40);
    display.print("GW: ");
    display.print(WiFi.gatewayIP());

    display.setCursor(4, 47);
    display.print(wifiConnectedSelection == 0 ? "> " : "  ");
    display.print("Disconnect");

    display.setCursor(4, 56);
    display.print(wifiConnectedSelection == 1 ? "> " : "  ");
    display.print("[ ");
    display.print(
        strcmp(
            wifiStorage.autoConnectSSID,
            WiFi.SSID().c_str()
        ) == 0 ? "x" : " "
    );
    display.print(" ] Auto Conn");

    display.display();
}

void drawWifiConfirmForget() {
    display.clearDisplay();
    drawWifiTopBar("Confirm");

    display.setTextColor(SH110X_WHITE);

    display.setCursor(2, 17);
    display.print("Forget network?");

    display.setCursor(2, 29);
    display.print(truncateSSID(wifiForgetSSID, 20));

    display.setCursor(4, 43);
    display.print(wifiConfirmSelection == 0 ? "> " : "  ");
    display.print("Yes");

    display.setCursor(4, 54);
    display.print(wifiConfirmSelection == 1 ? "> " : "  ");
    display.print("No");

    display.display();
}

void drawWifiSavedList() {
    display.clearDisplay();
    drawWifiTopBar("Saved networks");

    if (wifiStorage.count == 0) {
        display.setTextColor(SH110X_WHITE);
        drawCenteredText("No saved networks", 30, 1);
        display.display();
        return;
    }

    for (int i = 0; i < WIFI_VISIBLE_ITEMS; i++) {
        int itemIndex = wifiSavedScroll + i;

        if (itemIndex >= wifiStorage.count) {
            break;
        }

        int y = 14 + i * 10;

        display.setTextColor(SH110X_WHITE);
        display.setCursor(4, y + 1);

        display.print(itemIndex == wifiSavedSelected ? "> " : "  ");
        display.print(truncateSSID(
            String(wifiStorage.networks[itemIndex].ssid),
            WIFI_LIST_WIDTH
        ));
    }

    display.display();
}

void drawWifiPassword() {
    display.clearDisplay();
    drawWifiTopBar("Enter password");

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    display.setCursor(2, 15);
    display.print("SSID:");

    display.setCursor(2, 25);
    display.print(truncateSSID(wifiPendingSSID, 19));

    display.setCursor(2, 36);
    display.print("Password:");

    display.setCursor(2, 45);

    int length = wifiPasswordInput.length();
    int visibleCharacters = 19;
    int start = length > visibleCharacters
        ? length - visibleCharacters
        : 0;

    if (start > 0) {
        display.print(">");
    }

    for (int i = start; i < length; i++) {
        display.print('*');
    }

    display.setCursor(2, 54);
    display.print("Char: ");

    if (wifiPasswordChar == 95) {
        display.print("DONE");
    } else if (wifiPasswordChar == 0) {
        display.print("<SP>");
    } else {
        display.write((char)(wifiPasswordChar + 32));
    }

    if (wifiPasswordError) {
        display.setCursor(75, 54);
        display.print("Min 8!");
    }

    display.display();
}

void drawWifiConnecting() {
    display.clearDisplay();
    drawWifiTopBar("WiFi");

    display.setTextColor(SH110X_WHITE);
    drawCenteredText("Connecting...", 25, 1);

    display.setCursor(2, 42);
    display.print(truncateSSID(wifiPendingSSID, 20));

    display.display();
}

void drawWifiResult() {
    display.clearDisplay();
    drawWifiTopBar("WiFi");

    display.setTextColor(SH110X_WHITE);

    drawCenteredText(wifiResultMessage.c_str(), 23, 1);

    if (wifiSaveSucceeded) {
        drawCenteredText("Saved", 37, 1);
    } else if (WiFi.status() == WL_CONNECTED) {
        drawCenteredText("Not saved", 37, 1);
    }

    drawCenteredText("Left - Back", 51, 1);

    display.display();
}

// --------------------------------------------------
// WIFI CONNECTION
// --------------------------------------------------

void startWifiScan() {
    wifiScannerOpen = true;
    wifiView = WIFI_SCAN_LIST;

    if (wifiScanning) {
        display.clearDisplay();
        drawWifiTopBar("WiFi");
        display.setTextColor(SH110X_WHITE);
        drawCenteredText("Scanning...", 30, 1);
        display.display();

        screenDirty = false;
        return;
    }

    wifiNetworkCount = 0;
    wifiScanFailed = false;

    wifiSelected = 0;
    wifiScroll = 0;

    wifiScanning = true;

    display.clearDisplay();
    drawWifiTopBar("WiFi");
    display.setTextColor(SH110X_WHITE);
    drawCenteredText("Scanning...", 30, 1);
    display.display();

    screenDirty = false;

    WiFi.mode(WIFI_STA);
    WiFi.scanDelete();
    WiFi.scanNetworks(true, false);
}

void updateWifiScan() {
    if (!wifiScanning) {
        return;
    }

    int result = WiFi.scanComplete();

    if (result == WIFI_SCAN_RUNNING) {
        return;
    }

    wifiScanning = false;

    if (result == WIFI_SCAN_FAILED) {
        wifiScanFailed = true;
        wifiNetworkCount = 0;
    } else {
        wifiScanFailed = false;

        wifiNetworkCount = result;

        if (wifiNetworkCount > MAX_WIFI_NETWORKS) {
            wifiNetworkCount = MAX_WIFI_NETWORKS;
        }

        for (int i = 0; i < wifiNetworkCount; i++) {
            wifiNetworks[i] = WiFi.SSID(i);
            wifiEncrypted[i] = WiFi.encryptionType(i) != ENC_TYPE_NONE;
        }
    }

    WiFi.scanDelete();

    if (wifiSelected > wifiNetworkCount) {
        wifiSelected = wifiNetworkCount;
    }

    screenDirty = true;
}

void beginWifiConnection(const String& ssid, const String& password) {
    wifiPendingSSID = ssid;
    wifiPendingPassword = password;

    wifiConnecting = true;
    wifiConnectStart = millis();

    wifiView = WIFI_CONNECTING;
    screenDirty = true;

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    WiFi.begin(
        wifiPendingSSID.c_str(),
        wifiPendingPassword.c_str()
    );
}

void updateWifiConnection() {
    if (!wifiConnecting) {
        return;
    }

    wl_status_t status = WiFi.status();

    if (status == WL_CONNECTED) {
        wifiConnecting = false;

        wifiSaveSucceeded = saveNetwork(
            wifiPendingSSID,
            wifiPendingPassword
        );

        if (wifiScannerOpen) {
            wifiDetailAction = 0;
            wifiView = WIFI_DETAILS;
            screenDirty = true;
        }

        return;
    }

    if (status == WL_CONNECT_FAILED ||
        status == WL_NO_SSID_AVAIL ||
        millis() - wifiConnectStart >= WIFI_CONNECT_TIMEOUT) {

        wifiConnecting = false;
        wifiSaveSucceeded = false;
        if (wifiStorage.apAutoStart) startSelfHostedWiFi();

        if (wifiScannerOpen) {
            wifiResultMessage = "Connect failed";
            wifiView = WIFI_RESULT;
            screenDirty = true;
        }
    }
}

void connectSelectedNetwork() {
    String ssid = wifiNetworks[wifiSelectedNetwork];

    int savedIndex = findSavedNetwork(ssid);

    if (!wifiEncrypted[wifiSelectedNetwork]) {
        beginWifiConnection(ssid, "");
        return;
    }

    if (savedIndex >= 0) {
        beginWifiConnection(
            ssid,
            String(wifiStorage.networks[savedIndex].password)
        );

        return;
    }

    wifiPendingSSID = ssid;
    wifiPasswordInput = "";
    wifiPasswordChar = 65;
    wifiPasswordError = false;

    wifiView = WIFI_PASSWORD;
    screenDirty = true;
}

void startSavedAutoConnect() {
    if (wifiStorage.autoConnectSSID[0] == '\0') {
        return;
    }

    int index = findSavedNetwork(
        String(wifiStorage.autoConnectSSID)
    );

    if (index < 0) {
        wifiStorage.autoConnectSSID[0] = '\0';
        saveWifiStorage();
        return;
    }

    wifiPendingSSID = String(wifiStorage.networks[index].ssid);
    wifiPendingPassword = String(wifiStorage.networks[index].password);

    wifiConnecting = true;
    wifiConnectStart = millis();

    WiFi.mode(WIFI_STA);

    WiFi.begin(
        wifiPendingSSID.c_str(),
        wifiPendingPassword.c_str()
    );
}

void startForgetConfirmation(const String& ssid, WifiView returnView) {
    wifiForgetSSID = ssid;
    wifiForgetReturnView = returnView;
    wifiConfirmSelection = 1;
    wifiView = WIFI_CONFIRM_FORGET;
    screenDirty = true;
}

void goHome() {
    if (menuLocation != HOME) {
        changeMenuLocation(HOME);
    }
}

void closeWifiScanner() {
    wifiScannerOpen = false;
    screenDirty = true;
}

// --------------------------------------------------
// SETUP
// --------------------------------------------------

void setup() {
    for (int i = 0; i < 5; i++) {
        pinMode(buttons[i], INPUT_PULLUP);
    }

    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);

    Wire.begin(D2, D1);

    if (!display.begin(0x3C, true)) {
        while (true) {
            delay(100);
        }
    }

    randomSeed(analogRead(A0));

    loadWifiStorage();

    if (!LittleFS.begin()) {
        display.clearDisplay();
        display.setTextColor(SH110X_WHITE);
        drawCenteredText("LittleFS error", 25, 1);
        display.display();

        while (true) {
            delay(100);
        }
    }

    ensureUserDirectories();

	loadSerialPortSetting();

	if (serialPortEnabled) {
		startSerialPort();
	}

	WiFi.persistent(false);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    WiFi.setAutoReconnect(true);
    startSavedAutoConnect();
    if (wifiStorage.apAutoStart) {
        wifiApFallbackAt = millis() + (wifiStorage.autoConnectSSID[0] ? WIFI_CONNECT_TIMEOUT : 1500);
        wifiApAutoStartPending = true;
    }

    drawWelcome();
    welcomeStart = millis();
}

// --------------------------------------------------
// LOOP
// --------------------------------------------------

void loop() {
    if (millis() - welcomeStart < 3000) {
        return;
    }

    uint32_t loopNowMicros = micros();
    if (debugLastLoopMicros != 0) {
        uint32_t loopGap = loopNowMicros - debugLastLoopMicros;
        if (loopGap > debugMaxLoopGapMicros) {
            debugMaxLoopGapMicros = loopGap;
        }
    }
    debugLastLoopMicros = loopNowMicros;

    time_t debugNowEpoch = time(nullptr);
    unsigned long debugNowMillis = millis();
    if (debugNowEpoch > 1700000000) {
        if (debugLastClockSampleEpoch > 0 &&
            debugNowEpoch - debugLastClockSampleEpoch >= 10) {
            unsigned long elapsedMillis = debugNowMillis - debugLastClockSampleMillis;
            unsigned long elapsedSeconds = (unsigned long)(debugNowEpoch - debugLastClockSampleEpoch);
            if (elapsedSeconds > 0) {
                debugClockRatePercent = (int)((elapsedMillis * 100UL) / (elapsedSeconds * 1000UL));
            }
        }
        if (debugLastClockSampleEpoch == 0 ||
            debugNowEpoch - debugLastClockSampleEpoch >= 10) {
            debugLastClockSampleEpoch = debugNowEpoch;
            debugLastClockSampleMillis = debugNowMillis;
        }
    }

    updateWifiScan();
    updateWifiConnection();
    if (wifiApAutoStartPending && !wifiApStarted &&
        (long)(millis() - wifiApFallbackAt) >= 0 &&
        WiFi.status() != WL_CONNECTED && !wifiConnecting) {
        wifiApAutoStartPending = false;
        if (wifiStorage.apAutoStart) startSelfHostedWiFi();
    }
    if (WiFi.status() == WL_CONNECTED) wifiApAutoStartPending = false;
    updateAudioPlayer();
	updateSerialPort();

    if (inDebugWindow && millis() - debugLastRefresh >= 500) {
        debugLastRefresh = millis();
        screenDirty = true;
    }

    if (WiFi.status() == WL_CONNECTED && !ntpConfigured) {
        configTime("CET-1CEST,M3.5.0,M10.5.0/3",
                   "pool.ntp.org",
                   "time.google.com");
        ntpConfigured = true;
    }

    if (menuLocation == HOME ||
        menuLocation == GAMES ||
        menuLocation == APPS ||
        menuLocation == SETTINGS) {
        time_t now = time(nullptr);

        if (now > 1700000000) {
            struct tm timeInfo;
            localtime_r(&now, &timeInfo);

            if (timeInfo.tm_min != lastDisplayedMinute) {
                lastDisplayedMinute = timeInfo.tm_min;

                if (!inGame && !inCalculator && !inFileBrowser &&
                    !inFileUploader && !inAudioPlayer && !inClockApp &&
                    !inWebServerSettings && !wifiScannerOpen) {
                    screenDirty = true;
                }
            }
        }

        if (inClockApp && now != lastClockDisplayedTime) {
            lastClockDisplayedTime = now;
            screenDirty = true;
        }
    }

    if (webServerEnabled) {
        server.handleClient();
    }

    if (screenDirty) {
        if (inGame) {
            drawSnakeGame();
        } else if (inCalculator) {
            drawCalculator();
        } else if (inFileBrowser) {
            drawFileBrowser();
        } else if (inFileUploader) {
            drawFileUploader();
        } else if (inAudioPlayer) {
            drawAudioPlayer();
        } else if (inClockApp) {
			drawClockApp();
        } else if (inSerialSettings) {
            drawSerialSettings();
        } else if (inSerialPortApp) {
            drawSerialPortApp();
        } else if (inWebServerSettings) {
            drawWebServerSettings();
        } else if (inDebugWindow) {
            drawDebugWindow();
        } else if (inSystemInfo) {
            drawSystemInfo();
        } else if (wifiScannerOpen) {
            switch (wifiView) {
                case WIFI_SCAN_LIST:
                    drawWifiScanner();
                    break;

                case WIFI_DETAILS:
                    drawWifiDetails();
                    break;

                case WIFI_SAVED_LIST:
                    drawWifiSavedList();
                    break;

                case WIFI_PASSWORD:
                    drawWifiPassword();
                    break;

                case WIFI_CONFIRM_FORGET:
                    drawWifiConfirmForget();
                    break;

                case WIFI_CONNECTING:
                    drawWifiConnecting();
                    break;

                case WIFI_RESULT:
                    drawWifiResult();
                    break;

                case WIFI_CONNECTED_INFO:
                    drawWifiConnectedInfo();
                    break;
            }
        } else {
            drawMenu();
        }

        screenDirty = false;
    }

    bool okPressed = buttonTriggered(0);
    bool upPressed = buttonTriggered(1, !inGame);
    bool downPressed = buttonTriggered(2, !inGame);
    bool leftPressed = buttonTriggered(3);
    bool rightPressed = buttonTriggered(4);

    if (!inSystemInfo && !inDebugWindow &&
        menuLocation == SETTINGS &&
        selected == settingsItemCount - 1) {

        if (okPressed) {
            systemInfoPressActive = true;
            systemInfoDebugOpened = false;
            systemInfoPressStart = millis();
        }

        if (systemInfoPressActive &&
            buttonState[0] == LOW &&
            !systemInfoDebugOpened &&
            millis() - systemInfoPressStart >= 3000) {

            systemInfoDebugOpened = true;
            systemInfoPressActive = false;
            inDebugWindow = true;
            debugLastRefresh = millis();
            screenDirty = true;
        }

        if (systemInfoPressActive && buttonState[0] == HIGH) {
            unsigned long pressDuration = millis() - systemInfoPressStart;
            systemInfoPressActive = false;

            if (!systemInfoDebugOpened && pressDuration < 3000) {
                inSystemInfo = true;
                screenDirty = true;
            }
        }
    }

    if (inDebugWindow) {
        const int debugCount = 16;
        if (upPressed && debugSelected > 0) {
            debugSelected--;
            if (debugSelected < debugScroll) debugScroll = debugSelected;
            screenDirty = true;
        }
        if (downPressed && debugSelected < debugCount - 1) {
            debugSelected++;
            if (debugSelected >= debugScroll + 3) debugScroll = debugSelected - 2;
            screenDirty = true;
        }
        if (okPressed && debugSelected == 10 && !piezoTestActive) {
            piezoTestActive = true;
            piezoTestStep = 0;
            piezoTestNext = millis();
            screenDirty = true;
        }
        if (leftPressed) {
            inDebugWindow = false;
            inSystemInfo = true;
            screenDirty = true;
        }
        return;
    }

    if (inSystemInfo) {
        const int infoCount = 7;
        if (upPressed && systemInfoScroll > 0) {
            systemInfoScroll--;
            screenDirty = true;
        }
        if (downPressed && systemInfoScroll < infoCount - 3) {
            systemInfoScroll++;
            screenDirty = true;
        }
        if (leftPressed || okPressed) {
            inSystemInfo = false;
            changeMenuLocation(SETTINGS);
            return;
        }
        return;
    }
	
    if (inSerialSettings) {
        if (leftPressed) {
            inSerialSettings = false;
            changeMenuLocation(SETTINGS);
            return;
        }
        if (okPressed) {
            setSerialPortEnabled(!serialPortEnabled);
            screenDirty = true;
        }
        return;
    }

	if (inSerialPortApp) {
		if (leftPressed) {
			inSerialPortApp = false;
			changeMenuLocation(APPS);
			return;
		}

		if (okPressed) {
			sendSerialPing();
			screenDirty = true;
		}

		return;
	}

    // WEB SERVER SETTINGS

    if (inWebServerSettings) {
        if (upPressed && webSettingsSelected > 0) {
            webSettingsSelected--;
            screenDirty = true;
        }

        if (downPressed && webSettingsSelected < 2) {
            webSettingsSelected++;
            screenDirty = true;
        }

        if (leftPressed) {
            inWebServerSettings = false;
            changeMenuLocation(SETTINGS);
            return;
        }

        if (okPressed) {
            if (webSettingsSelected == 0) {
                webMode = WEB_DEFAULT;
                screenDirty = true;
            } else if (webSettingsSelected == 1) {
                webMode = WEB_CUSTOM;
                screenDirty = true;
            } else if (webSettingsSelected == 2) {
                if (webServerEnabled) {
                    stopWebServer();
                } else {
                    startWebServer();
                }

                screenDirty = true;
            }
        }

        return;
    }

    // AUDIO PLAYER

    if (inAudioPlayer) {
        int count = getAudioFileCount();
        if (leftPressed) {
            stopAudioPlayback();
            inAudioPlayer = false;
            changeMenuLocation(APPS);
            return;
        }
        if (upPressed && audioSelected > 0) {
            audioSelected--;
            if (audioSelected < audioScroll) audioScroll = audioSelected;
            screenDirty = true;
        }
        if (downPressed && audioSelected < count - 1) {
            audioSelected++;
            if (audioSelected >= audioScroll + 4) audioScroll = audioSelected - 3;
            screenDirty = true;
        }
        if (okPressed && count > 0) {
            String filename = getAudioFileName(audioSelected);
            if (audioPlaying && audioCurrentName == filename) stopAudioPlayback();
            else startAudioPlayback(filename);
            screenDirty = true;
        }
        return;
    }

    // CLOCK

    if (inClockApp) {
        if (leftPressed) {
            inClockApp = false;
            changeMenuLocation(APPS);
            return;
        }

        return;
    }

    // FILE UPLOADER

    if (inFileUploader) {
        if (leftPressed) {
            inFileUploader = false;
            changeMenuLocation(APPS);
            return;
        }

        if (okPressed) {
            fileUploaderEnabled = !fileUploaderEnabled;

            if (fileUploaderEnabled && (WiFi.status() == WL_CONNECTED || wifiApStarted)) {
                startWebServer();
            }

            screenDirty = true;
        }

        return;
    }

    // FILE BROWSER

    if (inFileBrowser) {
        if (fileBrowserShowingFile) {
            bool canDelete = isDeletableUserFile(fileBrowserSelectedFile);

            if (fileBrowserDeleteConfirm) {
                if (leftPressed) {
                    fileBrowserDeleteConfirm = false;
                    screenDirty = true;
                    return;
                }

                if (upPressed || downPressed) {
                    fileBrowserDeleteSelection = 1 - fileBrowserDeleteSelection;
                    screenDirty = true;
                }

                if (okPressed) {
                    if (fileBrowserDeleteSelection == 0 &&
                        canDelete &&
                        !LittleFS.exists(fileBrowserSelectedFile)) {
                        fileBrowserShowingFile = false;
                    } else if (fileBrowserDeleteSelection == 0 && canDelete) {
                        if (LittleFS.remove(fileBrowserSelectedFile)) {
                            fileBrowserShowingFile = false;
                        }
                    } else {
                        fileBrowserDeleteConfirm = false;
                    }

                    screenDirty = true;
                }

                return;
            }

            if (leftPressed) {
                fileBrowserShowingFile = false;
                screenDirty = true;
                return;
            }

            if (okPressed && canDelete) {
                fileBrowserDeleteConfirm = true;
                fileBrowserDeleteSelection = 1;
                screenDirty = true;
            }

            return;
        }

        int count = getFileBrowserCount();

        if (upPressed && fileBrowserSelected > 0) {
            fileBrowserSelected--;
            screenDirty = true;
        }

        if (downPressed && fileBrowserSelected < count - 1) {
            fileBrowserSelected++;
            screenDirty = true;
        }

        if (fileBrowserSelected < fileBrowserScroll) {
            fileBrowserScroll = fileBrowserSelected;
            screenDirty = true;
        }

        if (fileBrowserSelected >=
            fileBrowserScroll + FILE_BROWSER_VISIBLE_ITEMS) {

            fileBrowserScroll =
                fileBrowserSelected - FILE_BROWSER_VISIBLE_ITEMS + 1;

            screenDirty = true;
        }

        if (leftPressed) {
            if (fileBrowserPath == "/user") {
                inFileBrowser = false;
                changeMenuLocation(APPS);
            } else {
                fileBrowserPath = getParentDirectory(fileBrowserPath);
                fileBrowserSelected = 0;
                fileBrowserScroll = 0;
                screenDirty = true;
            }

            return;
        }

        if (okPressed) {
            enterFileBrowserItem();
        }

        return;
    }

    // CALCULATOR

    if (inCalculator) {
        if (leftPressed) {
            if (calculatorCursor == 0) {
                inCalculator = false;
                screenDirty = true;
                return;
            }

            calculatorCursor--;
            screenDirty = true;
        }

        if (rightPressed) {
            if (calculatorCursor < 24) {
                calculatorCursor++;
            } else {
                calculatorCursor = 0;
            }

            screenDirty = true;
        }

        if (upPressed || downPressed) {
            int change = upPressed ? 1 : -1;

            if (calculatorCursor == 0) {
                calculatorNegative[0] = !calculatorNegative[0];
            } else if (calculatorCursor >= 1 && calculatorCursor <= 11) {
                int digitIndex = calculatorCursor - 1;

                calculatorDigits[0][digitIndex] =
                    (calculatorDigits[0][digitIndex] + 10 + change) % 10;
            } else if (calculatorCursor == 12) {
                calculatorOperator += change;

                if (calculatorOperator < 0) {
                    calculatorOperator = CALCULATOR_OPERATOR_COUNT - 1;
                }

                if (calculatorOperator >= CALCULATOR_OPERATOR_COUNT) {
                    calculatorOperator = 0;
                }
            } else if (calculatorCursor == 13) {
                calculatorNegative[1] = !calculatorNegative[1];
            } else {
                int digitIndex = calculatorCursor - 14;

                calculatorDigits[1][digitIndex] =
                    (calculatorDigits[1][digitIndex] + 10 + change) % 10;
            }

            calculatorHasResult = false;
            calculatorMathError = false;
            screenDirty = true;
        }

        if (okPressed) {
            calculateExpression();
            screenDirty = true;
        }

        return;
    }

    // SNAKE

    if (inGame) {
        if (gameOver) {
            if (leftPressed) {
                inGame = false;
                changeMenuLocation(GAMES);
                return;
            }

            if (okPressed) {
                startSnake();
            }

            return;
        }

        if (paused) {
            if (leftPressed) {
                inGame = false;
                changeMenuLocation(GAMES);
                return;
            }

            if (okPressed) {
                paused = false;
                lastSnakeUpdate = millis();
                screenDirty = true;
            }

            return;
        }

        if (okPressed) {
            paused = true;
            screenDirty = true;
            return;
        }

        if (upPressed) {
            changeDirection(0, -1);
        } else if (downPressed) {
            changeDirection(0, 1);
        } else if (leftPressed) {
            changeDirection(-1, 0);
        } else if (rightPressed) {
            changeDirection(1, 0);
        }

        if (millis() - lastSnakeUpdate >= getSnakeSpeed()) {
            lastSnakeUpdate = millis();
            updateSnake();
        }

        return;
    }

    // WIFI

    if (wifiScannerOpen) {
        if (wifiView == WIFI_CONNECTING) {
            if (leftPressed) {
                WiFi.disconnect();
                wifiConnecting = false;
                wifiView = WIFI_RESULT;
                wifiResultMessage = "Cancelled";
                screenDirty = true;
            }

            return;
        }

        if (wifiView == WIFI_CONNECTED_INFO) {
            if (WiFi.status() != WL_CONNECTED) {
                wifiView = WIFI_SCAN_LIST;
                screenDirty = true;
                return;
            }

            if (upPressed || downPressed) {
                wifiConnectedSelection =
                    wifiConnectedSelection == 0 ? 1 : 0;

                screenDirty = true;
            }

            if (leftPressed) {
                wifiView = WIFI_SCAN_LIST;
                screenDirty = true;
                return;
            }

            if (okPressed) {
                if (wifiConnectedSelection == 0) {
                    WiFi.disconnect();
                    wifiView = WIFI_SCAN_LIST;
                    wifiSelected = 0;
                    screenDirty = true;
                } else {
                    String currentSSID = WiFi.SSID();

                    if (strcmp(
                        wifiStorage.autoConnectSSID,
                        currentSSID.c_str()
                    ) == 0) {
                        wifiStorage.autoConnectSSID[0] = '\0';
                    } else {
                        currentSSID.toCharArray(
                            wifiStorage.autoConnectSSID,
                            sizeof(wifiStorage.autoConnectSSID)
                        );
                    }

                    saveWifiStorage();
                    screenDirty = true;
                }
            }

            return;
        }

        if (wifiView == WIFI_CONFIRM_FORGET) {
            if (upPressed || downPressed) {
                wifiConfirmSelection =
                    wifiConfirmSelection == 0 ? 1 : 0;

                screenDirty = true;
            }

            if (leftPressed) {
                wifiView = wifiForgetReturnView;
                screenDirty = true;
                return;
            }

            if (okPressed) {
                if (wifiConfirmSelection == 0) {
                    int forgetIndex = findSavedNetwork(wifiForgetSSID);

                    if (forgetIndex >= 0) {
                        if (strcmp(
                            wifiStorage.autoConnectSSID,
                            wifiForgetSSID.c_str()
                        ) == 0) {
                            wifiStorage.autoConnectSSID[0] = '\0';
                        }

                        forgetNetwork(forgetIndex);
                        saveWifiStorage();
                    }

                    if (wifiForgetReturnView == WIFI_SAVED_LIST) {
                        if (wifiSavedSelected >= wifiStorage.count &&
                            wifiSavedSelected > 0) {
                            wifiSavedSelected--;
                        }

                        if (wifiSavedScroll >= wifiStorage.count &&
                            wifiSavedScroll > 0) {
                            wifiSavedScroll--;
                        }

                        wifiView = WIFI_SAVED_LIST;
                    } else {
                        wifiDetailAction = 0;
                        wifiView = WIFI_SCAN_LIST;
                    }
                } else {
                    wifiView = wifiForgetReturnView;
                }

                screenDirty = true;
                return;
            }

            return;
        }

        if (wifiView == WIFI_RESULT) {
            if (leftPressed || okPressed) {
                wifiView = WIFI_SCAN_LIST;
                screenDirty = true;
            }

            return;
        }

        if (wifiView == WIFI_PASSWORD) {
            if (upPressed) {
                wifiPasswordChar++;

                if (wifiPasswordChar > 95) {
                    wifiPasswordChar = 0;
                }

                wifiPasswordError = false;
                screenDirty = true;
            }

            if (downPressed) {
                wifiPasswordChar--;

                if (wifiPasswordChar < 0) {
                    wifiPasswordChar = 95;
                }

                wifiPasswordError = false;
                screenDirty = true;
            }

            if (rightPressed) {
                if (wifiPasswordInput.length() > 0) {
                    wifiPasswordInput.remove(
                        wifiPasswordInput.length() - 1
                    );
                }

                wifiPasswordError = false;
                screenDirty = true;
            }

            if (leftPressed) {
                wifiView = WIFI_DETAILS;
                screenDirty = true;
                return;
            }

            if (okPressed) {
                if (wifiPasswordChar == 95) {
                    if (wifiPasswordInput.length() < 8) {
                        wifiPasswordError = true;
                        screenDirty = true;
                    } else {
                        beginWifiConnection(
                            wifiPendingSSID,
                            wifiPasswordInput
                        );
                    }
                } else if (wifiPasswordInput.length() < 63) {
                    wifiPasswordInput += (char)(wifiPasswordChar + 32);
                    wifiPasswordError = false;
                    screenDirty = true;
                }
            }

            return;
        }

        if (wifiView == WIFI_DETAILS) {
            int savedIndex = findSavedNetwork(
                wifiNetworks[wifiSelectedNetwork]
            );

            bool connected = WiFi.status() == WL_CONNECTED &&
                             WiFi.SSID() == wifiNetworks[wifiSelectedNetwork];

            int actionCount = savedIndex >= 0 ? 2 : 1;

            if (upPressed && wifiDetailAction > 0) {
                wifiDetailAction--;
                screenDirty = true;
            }

            if (downPressed && wifiDetailAction < actionCount - 1) {
                wifiDetailAction++;
                screenDirty = true;
            }

            if (leftPressed) {
                wifiView = WIFI_SCAN_LIST;
                screenDirty = true;
                return;
            }

            if (okPressed) {
                if (wifiDetailAction == 0) {
                    if (connected) {
                        WiFi.disconnect();
                        wifiView = WIFI_SCAN_LIST;
                        screenDirty = true;
                    } else {
                        connectSelectedNetwork();
                    }
                } else if (savedIndex >= 0) {
                    startForgetConfirmation(
                        wifiNetworks[wifiSelectedNetwork],
                        WIFI_DETAILS
                    );
                }
            }

            return;
        }

        if (wifiView == WIFI_SAVED_LIST) {
            if (leftPressed) {
                wifiView = WIFI_SCAN_LIST;
                screenDirty = true;
                return;
            }

            if (wifiStorage.count == 0) {
                return;
            }

            if (upPressed && wifiSavedSelected > 0) {
                wifiSavedSelected--;
                screenDirty = true;
            }

            if (downPressed &&
                wifiSavedSelected < wifiStorage.count - 1) {
                wifiSavedSelected++;
                screenDirty = true;
            }

            if (wifiSavedSelected < wifiSavedScroll) {
                wifiSavedScroll = wifiSavedSelected;
                screenDirty = true;
            }

            if (wifiSavedSelected >=
                wifiSavedScroll + WIFI_VISIBLE_ITEMS) {
                wifiSavedScroll =
                    wifiSavedSelected - WIFI_VISIBLE_ITEMS + 1;

                screenDirty = true;
            }

            if (okPressed) {
                startForgetConfirmation(
                    String(wifiStorage.networks[wifiSavedSelected].ssid),
                    WIFI_SAVED_LIST
                );
            }

            return;
        }

        if (wifiView == WIFI_SCAN_LIST) {
            if (wifiScanning) {
                if (leftPressed) {
                    closeWifiScanner();
                }

                return;
            }

            int connectedIndex = WiFi.status() == WL_CONNECTED ? 2 : -1;
            int networkStart = WiFi.status() == WL_CONNECTED ? 3 : 2;
            int totalItems = networkStart + wifiNetworkCount;

            if (upPressed && wifiSelected > 0) {
                wifiSelected--;
                screenDirty = true;
            }

            if (downPressed && wifiSelected < totalItems - 1) {
                wifiSelected++;
                screenDirty = true;
            }

            if (wifiSelected < wifiScroll) {
                wifiScroll = wifiSelected;
                screenDirty = true;
            }

            if (wifiSelected >= wifiScroll + WIFI_VISIBLE_ITEMS) {
                wifiScroll = wifiSelected - WIFI_VISIBLE_ITEMS + 1;
                screenDirty = true;
            }

            if (leftPressed) {
                closeWifiScanner();
                return;
            }

            if (okPressed) {
                if (wifiSelected == 0) {
                    startWifiScan();
                } else if (wifiSelected == 1) {
                    wifiView = WIFI_SAVED_LIST;
                    wifiSavedSelected = 0;
                    wifiSavedScroll = 0;
                    screenDirty = true;
                } else if (wifiSelected == connectedIndex) {
                    wifiConnectedSelection = 0;
                    wifiView = WIFI_CONNECTED_INFO;
                    screenDirty = true;
                } else {
                    int networkIndex =
                        wifiSelected - networkStart;

                    if (networkIndex >= 0 &&
                        networkIndex < wifiNetworkCount) {

                        wifiSelectedNetwork = networkIndex;
                        wifiDetailsScroll = 0;
                        wifiDetailAction = 0;
                        wifiView = WIFI_DETAILS;
                        screenDirty = true;
                    }
                }
            }

            return;
        }
    }

    // MAIN MENU

    int itemCount = getMenuItemCount();

    if (upPressed && selected > 0) {
        selected--;
        menuSelections[menuLocation] = selected;
        screenDirty = true;
    }

    if (downPressed && selected < itemCount - 1) {
        selected++;
        menuSelections[menuLocation] = selected;
        screenDirty = true;
    }

    if (leftPressed) {
        goHome();
        return;
    }

    if (okPressed && selected >= 0 && selected < itemCount &&
        !(menuLocation == SETTINGS && selected == settingsItemCount - 1)) {
        if (menuLocation == HOME) {
            if (selected == 0) {
                changeMenuLocation(GAMES);
            } else if (selected == 1) {
                changeMenuLocation(APPS);
            } else if (selected == 2) {
                changeMenuLocation(SETTINGS);
            }
        } else if (menuLocation == GAMES && selected == 0) {
            inGame = true;
            startSnake();
        } else if (menuLocation == APPS && selected == 0) {
            memset(calculatorDigits, 0, sizeof(calculatorDigits));

            calculatorNegative[0] = false;
            calculatorNegative[1] = false;

            calculatorOperator = 0;
            calculatorCursor = 0;
            calculatorHasResult = false;
            calculatorMathError = false;

            inCalculator = true;
            screenDirty = true;
        } else if (menuLocation == APPS && selected == 1) {
            inFileBrowser = true;
            fileBrowserPath = "/user";
            fileBrowserSelected = 0;
            fileBrowserScroll = 0;
            fileBrowserShowingFile = false;
            fileBrowserDeleteConfirm = false;
            fileBrowserDetailSelection = 0;
            fileBrowserDeleteSelection = 1;
            screenDirty = true;
        } else if (menuLocation == APPS && selected == 2) {
            openFileUploader();
        } else if (menuLocation == APPS && selected == 3) {
            openAudioPlayer();
        } else if (menuLocation == APPS && selected == 4) {
            inClockApp = true;
            lastClockDisplayedTime = 0;
            screenDirty = true;
        } else if (menuLocation == SETTINGS && selected == 0) {
            wifiScannerOpen = true;
            startWifiScan();
        } else if (menuLocation == SETTINGS && selected == 1) {
            inWebServerSettings = true;
            webSettingsSelected = 0;
            screenDirty = true;
        } else if (menuLocation == SETTINGS && selected == 2) {
            inSerialSettings = true;
            screenDirty = true;
        }
    }
}
