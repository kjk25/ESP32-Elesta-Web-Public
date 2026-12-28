#include <Arduino.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WebSocketsServer.h>
#include <elesta_protocol.h>
#include <service_points.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <ctime>
#include <mutex>
#include <deque>
#include <vector>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "mbedtls/base64.h"

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif

#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif

#ifndef AP_PASSWORD
#error "AP_PASSWORD muss ueber secrets.yaml (esp_pwd) gesetzt werden."
#endif

#ifndef WEB_USERNAME
#error "WEB_USERNAME muss ueber secrets.yaml (esp_user) gesetzt werden."
#endif

#ifndef MQTT_BROKER
#define MQTT_BROKER ""
#endif

#ifndef MQTT_USER
#define MQTT_USER ""
#endif

#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD ""
#endif

static const char *TAG = "heizung_elesta";
const char FW_VERSION[] = "0.1.171";

namespace {
constexpr uint16_t REG_AUSSEN = 0x000A;
constexpr uint16_t REG_VORLAUF_IST = 0x000E;
constexpr uint16_t REG_WW_IST = 0x0003;
constexpr uint16_t REG_WW_SOLL = 0x0004;
constexpr uint16_t REG_PUFFER_IST = 0x0018;
constexpr uint16_t REG_PUFFER_SOLL = 0x0019;
constexpr uint16_t REG_WW_SOLL_DISPLAY = 0x00CF;
constexpr uint16_t REG_PUFFER_SOLL_DISPLAY = 0x0119;
constexpr uint16_t REG_BH1_STUNDEN = 0x001E;
constexpr uint16_t REG_BH2_STUNDEN = 0x001F;
constexpr uint16_t REG_STUFE3_STUNDEN = 0x0021;
constexpr uint16_t REG_WW_ELEKTRISCH_STUNDEN = 0x0025;
constexpr uint16_t REG_BH1_EINSCHALTUNGEN = 0x0028;
constexpr uint16_t REG_BH2_EINSCHALTUNGEN = 0x0029;
constexpr uint16_t REG_STUFE3_EINSCHALTUNGEN = 0x002B;
constexpr uint16_t REG_VORLAUF_SOLL = 0x00D1;
constexpr uint16_t REG_WE_LEISTUNG_IST = 0x002D;
constexpr uint16_t REG_WW_ELEKTRISCH_EINSCHALTUNGEN = 0x002F;
constexpr uint16_t REG_APPLIKATION = 0x00DB;
constexpr uint16_t REG_CLOCK_TIME = 0x0001;
constexpr uint16_t REG_CLOCK_DATE = 0x0002;
constexpr uint16_t REG_CLOCK_YEAR = 0x0007;
constexpr uint16_t REG_CLOCK_MONTH = 0x0008;
constexpr uint16_t REG_CLOCK_DAY = 0x0009;
constexpr uint16_t REG_CLOCK_HOUR = 0x000F;
constexpr uint16_t REG_CLOCK_MINUTE = 0x0010;
constexpr uint16_t REG_SERVICE_90 = 0x005A;
constexpr uint16_t REG_SERVICE_91 = 0x005B;
constexpr uint16_t REG_SERVICE_92 = 0x005C;
constexpr uint16_t REG_SERVICE_95 = 0x026A; // Parameter-change date, captured from PC software.
constexpr uint16_t REG_PARAMETER_CHANGE_COUNT = 0x0269;
constexpr uint16_t REG_SERVICE_96 = 0x0060;
constexpr uint16_t REG_SERVICE_97 = 0x0061;
constexpr uint16_t REG_SERVICE_98 = 0x0062;
constexpr uint16_t REG_SERVICE_99 = 0x0063;
constexpr uint16_t REG_RDO_TYPE = 0x00CB;
constexpr uint16_t REG_BAUD_RATE = 0x0089;
constexpr uint16_t REG_DISPLAY_1 = 0x0082;
constexpr uint16_t REG_WW_PUMP_POSTRUN = 0x00C5;
constexpr uint16_t REG_FEHLER_90 = 0x00F0;
constexpr uint16_t REG_FEHLER_91 = 0x00F1;
constexpr uint16_t REG_FEHLER_92 = 0x00F2;
constexpr uint16_t REG_FEHLER_93 = 0x00F3;
constexpr uint16_t REG_FEHLER_94 = 0x00F4;
constexpr uint16_t REG_FEHLER_95 = 0x00F5;
constexpr uint32_t AP_TIMEOUT_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t WIFI_RECONNECT_AP_DELAY_MS = 5UL * 60UL * 1000UL;
constexpr uint8_t SLOW_REGISTERS_PER_CYCLE = 6;

constexpr uint16_t FAST_REGISTERS[] = {
    REG_AUSSEN,
    REG_VORLAUF_IST,
    REG_VORLAUF_SOLL,
    REG_WW_IST,
    REG_WW_SOLL,
    REG_WW_SOLL_DISPLAY,
    REG_PUFFER_IST,
    REG_PUFFER_SOLL,
    REG_PUFFER_SOLL_DISPLAY,
    REG_WE_LEISTUNG_IST,
};

constexpr uint16_t SLOW_REGISTERS[] = {
    0x003B, // Zone 1 circle mode (1 = heating), matched against PC screenshot.
    0x0296, // WP operating state (17 = EVU lock).
    REG_BH1_STUNDEN,
    REG_BH2_STUNDEN,
    REG_STUFE3_STUNDEN,
    REG_WW_ELEKTRISCH_STUNDEN,
    REG_BH1_EINSCHALTUNGEN,
    REG_BH2_EINSCHALTUNGEN,
    REG_STUFE3_EINSCHALTUNGEN,
    REG_WW_ELEKTRISCH_EINSCHALTUNGEN,
    REG_APPLIKATION,
    REG_FEHLER_90,
    REG_FEHLER_91,
    REG_FEHLER_92,
    REG_FEHLER_93,
    REG_FEHLER_94,
    REG_FEHLER_95,
};

// Background polling is intentionally limited to the truly dynamic values.
// Service/tech/clock candidate registers stay on-demand and are not polled by the periodic loop.
constexpr uint16_t DYNAMIC_BACKGROUND_REGISTERS[] = {
    REG_AUSSEN,
    REG_VORLAUF_IST,
    REG_VORLAUF_SOLL,
    REG_WW_IST,
    REG_WW_SOLL,
    REG_WW_SOLL_DISPLAY,
    REG_PUFFER_IST,
    REG_PUFFER_SOLL,
    REG_PUFFER_SOLL_DISPLAY,
    REG_WE_LEISTUNG_IST,
    REG_BH1_STUNDEN,
    REG_BH2_STUNDEN,
    REG_STUFE3_STUNDEN,
    REG_WW_ELEKTRISCH_STUNDEN,
    REG_BH1_EINSCHALTUNGEN,
    REG_BH2_EINSCHALTUNGEN,
    REG_STUFE3_EINSCHALTUNGEN,
    REG_WW_ELEKTRISCH_EINSCHALTUNGEN,
    REG_APPLIKATION,
    REG_FEHLER_90,
    REG_FEHLER_91,
    REG_FEHLER_92,
    REG_FEHLER_93,
    REG_FEHLER_94,
    REG_FEHLER_95,
};

constexpr uint16_t ERROR_REGISTERS[] = {
    REG_FEHLER_90,
    REG_FEHLER_91,
    REG_FEHLER_92,
    REG_FEHLER_93,
    REG_FEHLER_94,
    REG_FEHLER_95,
};

constexpr uint16_t CLOCK_REGISTERS[] = {
    REG_CLOCK_TIME,
    REG_CLOCK_DATE,
};

constexpr uint16_t CLOCK_CANDIDATE_REGISTERS[] = {
    0x0000,
    0x0001,
    0x0002,
    0x0003,
    0x0004,
    0x0005,
    0x0006,
    0x0007,
    0x0008,
    0x0009,
    0x000A,
    0x000B,
    0x000C,
    0x000D,
    0x000E,
    0x000F,
    0x0010,
    0x0011,
    0x0012,
    0x0013,
    0x0014,
    0x0015,
    0x0016,
    0x0017,
    0x0018,
    0x0019,
    0x001A,
    0x001B,
    0x001C,
    0x001D,
    0x0050,
    0x0051,
    0x0052,
    0x0053,
    0x0054,
    0x0055,
    0x0056,
    0x0057,
    0x0058,
    0x0059,
    0x005A,
    0x005B,
    0x005C,
    0x005D,
    0x005E,
    0x005F,
    0x0060,
    0x0061,
    0x0062,
    0x0063,
};

constexpr uint16_t SERVICE_REGISTERS[] = {
    0x003C, 0x003D, 0x003E, // Room frost/reduced/normal.
    0x0046, 0x0047, 0x0049, // WW frost/reduced/Legionella.
    0x0048, // WW normal setpoint, mapped in the original ESPHome configuration.
    REG_SERVICE_90,
    REG_SERVICE_91,
    REG_SERVICE_92,
    REG_SERVICE_95,
    REG_PARAMETER_CHANGE_COUNT,
    REG_SERVICE_96,
    REG_SERVICE_97,
    REG_RDO_TYPE,
    REG_SERVICE_99,
};

constexpr uint16_t IO_REGISTERS[] = {
    0x0050,
    0x0051,
    0x0052,
    0x0053,
    0x0054,
    0x0058,
    0x0059,
    0x005A,
    0x005B,
    0x005C,
    0x011A,
    0x011B,
    0x011F,
    0x0120,
    0x0158,
    0x0159,
    0x015A,
    0x025F,
    0x0260,
    0x0261,
    0x0262,
    0x02BC,
    0x02BD,
    0x02BE,
};

constexpr uint16_t TECH1_REGISTERS[] = {
    0x0064,
    0x0066,
    0x006E,
    0x006F,
    0x0070,
    0x0071,
    0x0074,
    0x0075,
    0x0076,
    0x0078,
    0x0079,
    0x007A,
    0x007B,
    0x007C,
    0x007D,
    0x007E,
    0x007F,
    0x0080,
    0x0081,
    0x0082,
    0x0083,
    0x0084,
    0x0085,
    0x0087,
    0x0088,
    0x0089,
    0x008A,
    0x008B,
    0x008C,
    0x008F,
    0x0096,
    0x0097,
    0x0098,
    0x0099,
    0x009A,
    0x00A0,
    0x00A1,
    0x00A2,
    0x00A4,
    0x00A5,
    0x00A7,
    0x00A8,
    0x00A9,
    0x00AA,
    0x00AB,
    0x00AC,
    0x00AF,
    0x00B0,
    0x00B1,
    0x00B4,
    0x00B5,
    0x00B6,
    0x00B7,
    0x00B9,
    0x00BA,
    0x00BB,
    0x00BC,
    0x00BE,
    0x00BF,
    0x00C0,
    0x00C1,
    0x00C4,
    REG_WW_PUMP_POSTRUN,
    0x00C6,
    0x00C7,
};

constexpr uint16_t TECH2_REGISTERS[] = {
    0x0325,
    0x0327,
    0x032C,
    0x0331,
    0x0334,
    0x0335,
    0x0338,
    0x0339,
    0x033A,
    0x033B,
    0x033E,
    0x033F,
    0x0340,
    0x034E,
    0x0350,
    0x0352,
    0x0353,
    0x0358,
    0x0359,
    0x035A,
    0x035B,
    0x035E,
    0x0370,
    0x0371,
    0x0372,
    0x0373,
    0x0381,
    0x039D,
    0x039E,
    0x01BC,
    0x01BE,
    0x01BF,
    0x01C2,
    0x01C3,
    0x01C4,
    0x01C6,
    0x01C7,
    0x01C9,
    0x01CD,
    0x01F1,
    0x01F2,
    0x01F3,
    0x01F4,
    0x0212,
    0x021C,
    0x021F,
};

struct RegisterValue {
    uint16_t reg;
    float value = NAN;
    bool seen = false;
    bool hasValue = false;
    uint8_t status = 0;
};

struct StatusState {
    float aussen = NAN;
    float vorlaufIst = NAN;
    float vorlaufSoll = NAN;
    float wwIst = NAN;
    float wwSoll = NAN;
    float pufferIst = NAN;
    float pufferSoll = NAN;
    float leistung = 68.0f;
    float bh1Stunden = 0.0f;
    float bh2Stunden = 0.0f;
    float stufe3Stunden = 0.0f;
    float wwElektrischStunden = 0.0f;
    float bh1Einschaltungen = 0.0f;
    float bh2Einschaltungen = 0.0f;
    float stufe3Einschaltungen = 0.0f;
    float wwElektrischEinschaltungen = 0.0f;
    float applikation = 0.0f;
    float service91 = NAN;
    float service92 = NAN;
    float service95 = NAN;
    float service98 = NAN;
    float clockTime = NAN;
    float clockDate = NAN;
    float clockYear = NAN;
    float clockMonth = NAN;
    float clockDay = NAN;
    float clockHour = NAN;
    float clockMinute = NAN;
    float fehler90 = 0.0f;
    float fehler91 = 0.0f;
    float fehler92 = 0.0f;
    float fehler93 = 0.0f;
    float fehler94 = 0.0f;
    float fehler95 = 0.0f;
    uint32_t lastUpdateMs = 0;
    uint32_t readCount = 0;
    size_t registerValueCount = 0;
    char modus[16] = "Unbekannt";
    char fehler[32] = "Keine";
    std::array<RegisterValue, (sizeof(SLOW_REGISTERS) + sizeof(CLOCK_CANDIDATE_REGISTERS) + sizeof(SERVICE_REGISTERS) + sizeof(IO_REGISTERS) + sizeof(TECH1_REGISTERS) + sizeof(TECH2_REGISTERS)) / sizeof(uint16_t)> registerValues = {};
};

std::mutex g_state_mutex;
std::mutex g_uart_tx_mutex;
struct ScheduleDay {
    std::array<uint8_t, 6> points{};
    uint32_t revision = 0;
    uint32_t ack_revision = 0;
    uint8_t ack_status = 0xFF;
};
ScheduleDay g_schedules[2][7]; // WW (0), Zone 1 (1); protected by g_state_mutex.
constexpr size_t SERVICE_POINT_COUNT = sizeof(SERVICE_POINTS) / sizeof(SERVICE_POINTS[0]);
int g_service_target = -1; // Protected by g_state_mutex; isolated from normal status values.
elesta::Reading g_service_reading{};
uint32_t g_service_revision = 0;
elesta::Reading g_service_values[SERVICE_POINT_COUNT]{};
bool g_service_seen[SERVICE_POINT_COUNT]{};
uint32_t g_service_read_ms[SERVICE_POINT_COUNT]{};
StatusState g_state;
elesta::Parser g_parser;
Preferences g_preferences;
WebSocketsServer g_websocket(81);

// Shared browser session across HTTP :80 and WebSocket :81. Passwords never
// appear in HTML, JavaScript, URLs, status responses or cookies.
char g_web_basic_header[6 + 4 * ((sizeof(WEB_USERNAME) + sizeof(AP_PASSWORD) + 1) / 3) + 1] = "Basic ";
char g_web_session_token[65] = {};
char g_web_session_cookie[160] = {};

static bool auth_equal(const char *value, size_t size, const char *expected) {
    const size_t expected_size = strlen(expected);
    if (size != expected_size) return false;
    volatile unsigned char difference = 0;
    for (size_t i = 0; i < size; ++i) {
        difference |= static_cast<unsigned char>(value[i]) ^ static_cast<unsigned char>(expected[i]);
    }
    return difference == 0;
}

static bool valid_session_cookie(const char *cookies) {
    constexpr char prefix[] = "elesta_session=";
    if (!cookies || g_web_session_token[0] == '\0') return false;
    const char *cursor = cookies;
    while (*cursor) {
        while (*cursor == ' ' || *cursor == '\t' || *cursor == ';') ++cursor;
        const char *end = strchr(cursor, ';');
        if (!end) end = cursor + strlen(cursor);
        const char *trimmed_end = end;
        while (trimmed_end > cursor && (trimmed_end[-1] == ' ' || trimmed_end[-1] == '\t')) --trimmed_end;
        const size_t size = static_cast<size_t>(trimmed_end - cursor);
        if (size >= sizeof(prefix) - 1 && strncmp(cursor, prefix, sizeof(prefix) - 1) == 0) {
            return auth_equal(cursor + sizeof(prefix) - 1, size - (sizeof(prefix) - 1), g_web_session_token);
        }
        cursor = *end ? end + 1 : end;
    }
    return false;
}

static void start_web_auth() {
    constexpr char credentials[] = WEB_USERNAME ":" AP_PASSWORD;
    size_t encoded_size = 0;
    ESP_ERROR_CHECK(mbedtls_base64_encode(
        reinterpret_cast<unsigned char *>(g_web_basic_header + 6), sizeof(g_web_basic_header) - 6,
        &encoded_size, reinterpret_cast<const unsigned char *>(credentials), sizeof(credentials) - 1));
    uint8_t random[32];
    esp_fill_random(random, sizeof(random));
    constexpr char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(random); ++i) {
        g_web_session_token[2 * i] = hex[random[i] >> 4];
        g_web_session_token[2 * i + 1] = hex[random[i] & 15];
    }
    snprintf(g_web_session_cookie, sizeof(g_web_session_cookie),
        "elesta_session=%s; Path=/; HttpOnly; SameSite=Strict", g_web_session_token);
}

static esp_err_t authenticated_http_handler(httpd_req_t *req) {
    bool authenticated = false;
    const size_t cookie_size = httpd_req_get_hdr_value_len(req, "Cookie");
    if (cookie_size > 0 && cookie_size < 1024) {
        char cookies[1024];
        if (httpd_req_get_hdr_value_str(req, "Cookie", cookies, sizeof(cookies)) == ESP_OK) {
            authenticated = valid_session_cookie(cookies);
        }
    }
    if (!authenticated) {
        char authorization[sizeof(g_web_basic_header)];
        const size_t size = httpd_req_get_hdr_value_len(req, "Authorization");
        if (size == strlen(g_web_basic_header) &&
            httpd_req_get_hdr_value_str(req, "Authorization", authorization, sizeof(authorization)) == ESP_OK &&
            auth_equal(authorization, size, g_web_basic_header)) {
            authenticated = true;
            httpd_resp_set_hdr(req, "Set-Cookie", g_web_session_cookie);
        }
    }
    if (!authenticated) {
        httpd_resp_set_status(req, "401 Unauthorized");
        httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"ESP32-Elesta-Web\", charset=\"UTF-8\"");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        httpd_resp_set_type(req, "text/plain; charset=utf-8");
        return httpd_resp_sendstr(req, "Anmeldung erforderlich.");
    }
    const auto *route = static_cast<const httpd_uri_t *>(req->user_ctx);
    req->user_ctx = route->user_ctx;
    return route->handler(req);
}

static esp_err_t register_authenticated_uri(httpd_handle_t server, httpd_uri_t *route) {
    httpd_uri_t protected_route = *route;
    protected_route.handler = authenticated_http_handler;
    protected_route.user_ctx = route; // Original static descriptor survives registration.
    return httpd_register_uri_handler(server, &protected_route);
}

uint32_t g_last_ws_push_ms = 0;
uint32_t g_last_ws_read_count = 0;
uint32_t g_ap_started_ms = 0;
uint32_t g_wifi_lost_ms = 0;
bool g_ap_running = false;
bool g_wifi_was_connected = false;
bool g_sniffer_mode = false;
WiFiClient g_mqtt_transport;
PubSubClient g_mqtt_client(g_mqtt_transport);
std::atomic<bool> g_mqtt_connected{false};
std::atomic<bool> g_mqtt_configured{false};
std::atomic<bool> g_mqtt_config_pending{false};
std::mutex g_mqtt_config_mutex;
String g_mqtt_broker;
String g_mqtt_user;
String g_mqtt_password;
String g_mqtt_pending_broker;
String g_mqtt_pending_user;
String g_mqtt_pending_password;
uint16_t g_mqtt_port = 1883;
uint16_t g_mqtt_pending_port = 1883;
uint32_t g_mqtt_last_attempt_ms = 0;
uint32_t g_mqtt_last_publish_ms = 0;
uint32_t g_mqtt_last_read_count = 0;
std::mutex g_sniffer_mutex;
std::deque<String> g_sniffer_lines;
std::mutex g_dynamic_log_mutex;
bool g_dynamic_log_active = false;
uint32_t g_dynamic_log_start_ms = 0;
uint32_t g_dynamic_log_stop_ms = 0;
uint32_t g_dynamic_log_lines = 0;
std::vector<RegisterValue> g_dynamic_log_last_values;

constexpr char DYNAMIC_LOG_PATH[] = "/dynamic-values.csv";
constexpr char STATUS_HISTORY_PATH[] = "/status-history.jsonl";
constexpr char STATUS_HISTORY_OLD_PATH[] = "/status-history.previous.jsonl";
std::mutex g_history_mutex;
uint32_t g_history_sequence = 0;
uint32_t g_history_boot = 0;
int g_history_error_codes[6] = {-1,-1,-1,-1,-1,-1};
elesta::ClockDomain g_history_clock{}; // Protected by g_state_mutex.
uint32_t g_history_clock_ms = 0;
bool g_history_clock_valid = false;

struct WebAsset {
    const char *path;
    uint8_t *data;
    size_t size;
};
WebAsset g_web_assets[] = {
    {"/index.html", nullptr, 0},
    {"/style.css", nullptr, 0},
    {"/app.js", nullptr, 0},
    {"/backup.js", nullptr, 0}
};
size_t g_web_cache_bytes = 0;

static void cache_web_assets() {
    if (!psramFound()) {
        ESP_LOGW(TAG, "PSRAM unavailable; web assets use LittleFS streaming");
        return;
    }
    // Cache only static assets, never credentials or mutable log files.
    for (auto &asset : g_web_assets) {
        File file = LittleFS.open(asset.path, "r");
        if (!file) continue;
        const size_t size = file.size();
        if (size == 0 || size > 512 * 1024 || g_web_cache_bytes + size > 1024 * 1024) continue;
        auto *data = static_cast<uint8_t *>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!data) continue; // Never consume internal RAM for the asset cache.
        if (file.read(data, size) != size) {
            heap_caps_free(data);
            continue;
        }
        asset.data = data;
        asset.size = size;
        g_web_cache_bytes += size;
    }
    ESP_LOGI(TAG, "Web cache: %u bytes in PSRAM", static_cast<unsigned>(g_web_cache_bytes));
}


constexpr char DEFAULT_COMM_PROTOCOL[] = "RDO-com";
constexpr char DEFAULT_COMM_SERIAL_FORMAT[] = "9600 8N1";
constexpr char DEFAULT_COMM_FRAME_FORMAT[] = "Header-XOR + CRC-16/XMODEM";
constexpr char DEFAULT_COMM_COMMAND_FORMAT[] = "Data Points + Domain 0x000A";
String g_comm_protocol = DEFAULT_COMM_PROTOCOL;
String g_comm_serial_format = DEFAULT_COMM_SERIAL_FORMAT;
String g_comm_frame_format = DEFAULT_COMM_FRAME_FORMAT;
String g_comm_command_format = DEFAULT_COMM_COMMAND_FORMAT;

constexpr char MQTT_STATE_TOPIC[] = "elesta/rdo374/state";
constexpr char MQTT_AVAILABILITY_TOPIC[] = "elesta/rdo374/availability";
constexpr char MQTT_DEVICE_ID[] = "esp32_elesta_rdo374";
constexpr uint32_t MQTT_RECONNECT_INTERVAL_MS = 5000;
constexpr uint32_t MQTT_STATE_INTERVAL_MS = 2000;

struct MqttEntity {
    const char *id;
    const char *name;
    const char *field;
    const char *unit;
    const char *device_class;
    const char *state_class;
    const char *category;
};

constexpr MqttEntity MQTT_ENTITIES[] = {
    {"aussen", "Aussentemperatur", "aussen", "\u00B0C", "temperature", "measurement", ""},
    {"vorlauf_ist", "Vorlauf Ist", "vorlaufIst", "\u00B0C", "temperature", "measurement", ""},
    {"vorlauf_soll", "Vorlauf Soll", "vorlaufSoll", "\u00B0C", "temperature", "measurement", ""},
    {"warmwasser_ist", "Warmwasser Ist", "wwIst", "\u00B0C", "temperature", "measurement", ""},
    {"warmwasser_soll", "Warmwasser Soll", "wwSoll", "\u00B0C", "temperature", "measurement", ""},
    {"puffer_ist", "Puffer Ist", "pufferIst", "\u00B0C", "temperature", "measurement", ""},
    {"puffer_soll", "Puffer Soll", "pufferSoll", "\u00B0C", "temperature", "measurement", ""},
    {"leistung", "Waermeerzeuger Leistung", "leistung", "%", "", "measurement", ""},
    {"fehler_90", "Fehlerspeicher 90", "fehler90", "", "", "", "diagnostic"},
    {"fehler_91", "Fehlerspeicher 91", "fehler91", "", "", "", "diagnostic"},
    {"fehler_92", "Fehlerspeicher 92", "fehler92", "", "", "", "diagnostic"},
    {"fehler_93", "Fehlerspeicher 93", "fehler93", "", "", "", "diagnostic"},
    {"fehler_94", "Fehlerspeicher 94", "fehler94", "", "", "", "diagnostic"},
    {"fehler_95", "Fehlerspeicher 95", "fehler95", "", "", "", "diagnostic"},
    {"bh1_stunden", "Brennerstufe 1 Stunden", "bh1Stunden", "h", "", "total_increasing", ""},
    {"bh2_stunden", "Brennerstufe 2 Stunden", "bh2Stunden", "h", "", "total_increasing", ""},
    {"datenalter", "Elesta Daten-Wartezeit", "dataAge", "s", "duration", "measurement", "diagnostic"},
    {"antworten", "Elesta Registerantworten", "readCount", "", "", "total_increasing", "diagnostic"},
    {"uptime", "ESP32 Laufzeit", "uptime", "s", "duration", "measurement", "diagnostic"},
    {"wlan_rssi", "WLAN Signalstaerke", "wifiRssi", "dBm", "signal_strength", "measurement", "diagnostic"},
};

static esp_err_t wifi_config_handler(httpd_req_t *req);

static bool query_value(httpd_req_t *req, const char *key, char *out, size_t out_size) {
    if (!out || out_size == 0) {
        return false;
    }
    out[0] = '\0';
    const size_t query_len = httpd_req_get_url_query_len(req) + 1;
    if (query_len <= 1) {
        return false;
    }
    std::vector<char> query(query_len);
    if (httpd_req_get_url_query_str(req, query.data(), query.size()) != ESP_OK) {
        return false;
    }
    return httpd_query_key_value(query.data(), key, out, out_size) == ESP_OK;
}

static void initialize_register_values() {
    size_t index = 0;
    auto add_registers = [&](const uint16_t *registers, size_t count) {
        for (size_t i = 0; i < count && index < g_state.registerValues.size(); ++i) {
            bool exists = false;
            for (size_t n = 0; n < index; ++n) {
                if (g_state.registerValues[n].reg == registers[i]) {
                    exists = true;
                    break;
                }
            }
            if (exists) {
                continue;
            }
            g_state.registerValues[index].reg = registers[i];
            g_state.registerValues[index].value = NAN;
            g_state.registerValues[index].seen = false;
            g_state.registerValues[index].hasValue = false;
            g_state.registerValues[index].status = 0;
            ++index;
        }
    };
    add_registers(SLOW_REGISTERS, sizeof(SLOW_REGISTERS) / sizeof(SLOW_REGISTERS[0]));
    add_registers(CLOCK_CANDIDATE_REGISTERS, sizeof(CLOCK_CANDIDATE_REGISTERS) / sizeof(CLOCK_CANDIDATE_REGISTERS[0]));
    add_registers(SERVICE_REGISTERS, sizeof(SERVICE_REGISTERS) / sizeof(SERVICE_REGISTERS[0]));
    add_registers(IO_REGISTERS, sizeof(IO_REGISTERS) / sizeof(IO_REGISTERS[0]));
    add_registers(TECH1_REGISTERS, sizeof(TECH1_REGISTERS) / sizeof(TECH1_REGISTERS[0]));
    add_registers(TECH2_REGISTERS, sizeof(TECH2_REGISTERS) / sizeof(TECH2_REGISTERS[0]));
    g_state.registerValueCount = index;
}

static String url_decode(const char *value) {
    String out;
    if (!value) {
        return out;
    }

    for (size_t i = 0; value[i] != '\0'; ++i) {
        if (value[i] == '+') {
            out += ' ';
        } else if (value[i] == '%' && isxdigit(value[i + 1]) && isxdigit(value[i + 2])) {
            char hex[] = {value[i + 1], value[i + 2], '\0'};
            out += static_cast<char>(strtol(hex, nullptr, 16));
            i += 2;
        } else {
            out += value[i];
        }
    }
    return out;
}

static String form_value(const String &body, const char *key) {
    const String needle = String(key) + "=";
    int start = body.indexOf(needle);
    if (start < 0) {
        return "";
    }
    start += needle.length();
    int end = body.indexOf('&', start);
    if (end < 0) {
        end = body.length();
    }
    return url_decode(body.substring(start, end).c_str());
}

static String html_escape(const String &value) {
    String out;
    out.reserve(value.length());
    for (size_t i = 0; i < value.length(); ++i) {
        const char c = value[i];
        switch (c) {
            case '&':
                out += "&amp;";
                break;
            case '<':
                out += "&lt;";
                break;
            case '>':
                out += "&gt;";
                break;
            case '"':
                out += "&quot;";
                break;
            default:
                out += c;
                break;
        }
    }
    return out;
}

static String json_escape(const String &value) {
    String out;
    out.reserve(value.length() + 8);
    for (size_t i = 0; i < value.length(); ++i) {
        const char c = value[i];
        switch (c) {
            case '\\':
                out += "\\\\";
                break;
            case '"':
                out += "\\\"";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                out += c;
                break;
        }
    }
    return out;
}

static void append_sniffer_log(const char *label, const uint8_t *data, size_t len) {
    if (!data || len == 0) {
        return;
    }
    String line;
    line.reserve(24 + len * 3);
    line += String(millis());
    line += " ";
    line += label;
    line += ":";
    char byte_text[4];
    for (size_t i = 0; i < len; ++i) {
        snprintf(byte_text, sizeof(byte_text), " %02X", data[i]);
        line += byte_text;
    }
    std::lock_guard<std::mutex> lock(g_sniffer_mutex);
    g_sniffer_lines.push_back(line);
    while (g_sniffer_lines.size() > 500) {
        g_sniffer_lines.pop_front();
    }
}

static bool is_confidential_register(uint16_t reg) {
    return reg == REG_SERVICE_90 || reg == REG_SERVICE_96 || reg == REG_SERVICE_97;
}

static bool dynamic_log_value_changed(uint16_t reg, float value, uint8_t status) {
    for (auto &entry : g_dynamic_log_last_values) {
        if (entry.reg != reg) {
            continue;
        }
        const bool changed = entry.status != status ||
                             entry.hasValue != std::isfinite(value) ||
                             (std::isfinite(value) && std::fabs(entry.value - value) > 0.0005f);
        entry.value = value;
        entry.status = status;
        entry.hasValue = std::isfinite(value);
        entry.seen = true;
        return changed;
    }

    RegisterValue entry{};
    entry.reg = reg;
    entry.value = value;
    entry.status = status;
    entry.hasValue = std::isfinite(value);
    entry.seen = true;
    g_dynamic_log_last_values.push_back(entry);
    return true;
}

static void append_dynamic_log(uint16_t reg, float value, uint8_t status, uint32_t read_count) {
    if (!std::isfinite(value) || is_confidential_register(reg)) {
        return;
    }

    String line;
    char buffer[80];
    const uint32_t now = millis();
    {
        std::lock_guard<std::mutex> lock(g_dynamic_log_mutex);
        if (!g_dynamic_log_active) {
            return;
        }
        if (g_dynamic_log_stop_ms != 0 && static_cast<int32_t>(now - g_dynamic_log_stop_ms) >= 0) {
            g_dynamic_log_active = false;
            return;
        }
        if (!dynamic_log_value_changed(reg, value, status)) {
            return;
        }
        snprintf(buffer, sizeof(buffer), "%lu,%lu,0x%04X,%.3f,%u\n",
                 static_cast<unsigned long>(now),
                 static_cast<unsigned long>(read_count),
                 reg,
                 value,
                 status);
        line = buffer;
        ++g_dynamic_log_lines;
    }

    File file = LittleFS.open(DYNAMIC_LOG_PATH, "a");
    if (file) {
        file.print(line);
        file.close();
    }
}

static bool append_status_history(const String &source, const String &message, bool error, const String &time = "") {
    String event_time=time;
    if(!event_time.length()) {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        if(g_history_clock_valid) {
            struct tm value{};
            value.tm_year=g_history_clock.year-1900;value.tm_mon=g_history_clock.month-1;
            value.tm_mday=g_history_clock.day;value.tm_hour=g_history_clock.hour;
            value.tm_min=g_history_clock.minute;value.tm_sec=g_history_clock.second;value.tm_isdst=-1;
            time_t seconds=mktime(&value);
            seconds+=static_cast<uint32_t>(millis()-g_history_clock_ms)/1000;
            struct tm current{};localtime_r(&seconds,&current);
            char stamp[32];
            strftime(stamp,sizeof(stamp),"%Y-%m-%dT%H:%M:%S",&current);
            event_time=stamp;
        }
    }
    std::lock_guard<std::mutex> lock(g_history_mutex);
    File existing = LittleFS.open(STATUS_HISTORY_PATH, "r");
    const bool rotate = existing && existing.size() >= 65536;
    if (existing) existing.close();
    if (rotate) {
        LittleFS.remove(STATUS_HISTORY_OLD_PATH);
        if (!LittleFS.rename(STATUS_HISTORY_PATH, STATUS_HISTORY_OLD_PATH)) return false;
    }
    char metadata[160];
    snprintf(metadata,sizeof(metadata),"{\"id\":\"%08lX-%lu\",\"uptimeMs\":%lu,\"error\":%s,\"time\":",
        static_cast<unsigned long>(g_history_boot),static_cast<unsigned long>(++g_history_sequence),
        static_cast<unsigned long>(millis()),error?"true":"false");
    String line = metadata;
    line += event_time.length() ? "\"" + json_escape(event_time) + "\"" : "null";
    line += ",\"source\":\"" + json_escape(source.substring(0,32)) + "\",\"message\":\"" + json_escape(message.substring(0,768)) + "\"}\n";
    File file = LittleFS.open(STATUS_HISTORY_PATH,"a");
    if (!file) return false;
    // A separator isolates a partially written previous record after power loss.
    file.print('\n');
    const bool written = file.print(line) == line.length();
    file.flush();file.close();
    return written;
}

void update_value(uint16_t reg, float value, uint8_t status) {
    std::unique_lock<std::mutex> lock(g_state_mutex);
    g_state.lastUpdateMs = millis();
    g_state.readCount++;
    for (size_t i = 0; i < g_state.registerValueCount; ++i) {
        auto &entry = g_state.registerValues[i];
        if (entry.reg == reg) {
            entry.value = value;
            entry.seen = true;
            entry.hasValue = std::isfinite(value);
            entry.status = status;
            break;
        }
    }
    if (!std::isfinite(value)) {
        return;
    }
    switch (reg) {
        case REG_AUSSEN:
            g_state.aussen = value;
            break;
        case REG_VORLAUF_IST:
            g_state.vorlaufIst = value;
            break;
        case REG_VORLAUF_SOLL:
            g_state.vorlaufSoll = value;
            break;
        case REG_WW_IST:
            g_state.wwIst = value;
            break;
        case REG_WW_SOLL:
            // Alternative register is retained in raw params; only the display
            // target 00CF is used as the active WW setpoint.
            break;
        case REG_WW_SOLL_DISPLAY:
            g_state.wwSoll = value;
            break;
        case REG_PUFFER_IST:
            g_state.pufferIst = value;
            break;
        case REG_PUFFER_SOLL:
        case REG_PUFFER_SOLL_DISPLAY:
            g_state.pufferSoll = value;
            break;
        case REG_WE_LEISTUNG_IST:
            g_state.leistung = value;
            break;
        case REG_BH1_STUNDEN:
            g_state.bh1Stunden = value;
            break;
        case REG_BH2_STUNDEN:
            g_state.bh2Stunden = value;
            break;
        case REG_STUFE3_STUNDEN:
            g_state.stufe3Stunden = value;
            break;
        case REG_WW_ELEKTRISCH_STUNDEN:
            g_state.wwElektrischStunden = value;
            break;
        case REG_BH1_EINSCHALTUNGEN:
            g_state.bh1Einschaltungen = value;
            break;
        case REG_BH2_EINSCHALTUNGEN:
            g_state.bh2Einschaltungen = value;
            break;
        case REG_STUFE3_EINSCHALTUNGEN:
            g_state.stufe3Einschaltungen = value;
            break;
        case REG_WW_ELEKTRISCH_EINSCHALTUNGEN:
            g_state.wwElektrischEinschaltungen = value;
            break;
        case REG_APPLIKATION:
            g_state.applikation = value;
            break;
        case REG_CLOCK_TIME:
            g_state.clockTime = value;
            break;
        case REG_CLOCK_DATE:
            g_state.clockDate = value;
            break;
        case REG_CLOCK_YEAR:
            g_state.clockYear = value;
            break;
        case REG_CLOCK_MONTH:
            g_state.clockMonth = value;
            break;
        case REG_CLOCK_DAY:
            g_state.clockDay = value;
            break;
        case REG_CLOCK_HOUR:
            g_state.clockHour = value;
            break;
        case REG_CLOCK_MINUTE:
            g_state.clockMinute = value;
            break;
        case REG_SERVICE_91:
            g_state.service91 = value;
            break;
        case REG_SERVICE_92:
            g_state.service92 = value;
            break;
        case REG_SERVICE_95:
            g_state.service95 = value;
            break;
        case REG_SERVICE_98:
        case REG_RDO_TYPE:
            g_state.service98 = value;
            break;
        case REG_FEHLER_90:
            g_state.fehler90 = value;
            break;
        case REG_FEHLER_91:
            g_state.fehler91 = value;
            break;
        case REG_FEHLER_92:
            g_state.fehler92 = value;
            break;
        case REG_FEHLER_93:
            g_state.fehler93 = value;
            break;
        case REG_FEHLER_94:
            g_state.fehler94 = value;
            break;
        case REG_FEHLER_95:
            g_state.fehler95 = value;
            break;
        default:
            break;
    }
    const uint32_t read_count = g_state.readCount;
    bool record_error = false;
    int old_error = -1, new_error = 0;
    if (reg >= REG_FEHLER_90 && reg <= REG_FEHLER_95 && std::isfinite(value)) {
        const size_t slot = reg - REG_FEHLER_90;
        old_error = g_history_error_codes[slot]; new_error = static_cast<int>(std::round(value));
        record_error = old_error != new_error && (old_error >= 0 || new_error != 0);
        g_history_error_codes[slot] = new_error;
    }
    lock.unlock();
    if (record_error) {
        String message = "Fehlerspeicher "; message += String(90 + reg - REG_FEHLER_90);
        message += new_error ? ": Er " + String(new_error) : ": keine Fehlermeldung";
        append_status_history("Regler",message,new_error != 0);
    }
    append_dynamic_log(reg, value, status, read_count);
}

void update_reading(const elesta::Reading &reading) {
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        if (g_service_target >= 0) {
            const auto &point = SERVICE_POINTS[g_service_target];
            if (reading.route == point.route && reading.reg == point.reg) {
                g_service_reading = reading;
                g_service_values[g_service_target] = reading;
                g_service_seen[g_service_target] = true;
                g_service_read_ms[g_service_target] = millis();
                ++g_service_revision;
                return;
            }
        }
    }
    if (reading.reg >= 0x003C && reading.reg <= 0x003E && reading.route != 0x01) return;
    if (reading.reg == 0x003B && reading.route != 0x01) return;
    if (reading.reg == 0x0296 && reading.route != 0x00) return;
    if (reading.reg >= 0x0046 && reading.reg <= 0x0049 && reading.route != 0x15) return;
    if ((reading.reg == REG_WW_IST || reading.reg == REG_WW_SOLL || reading.reg == REG_WW_SOLL_DISPLAY) && reading.route != 0x15) return;
    update_value(reading.reg, elesta::is_unavailable_target_value(reading) ? NAN : reading.value, reading.status);
}

void update_clock_domain(const elesta::ClockDomain &clock) {
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_history_clock=clock;g_history_clock_ms=millis();
        g_history_clock_valid=clock.year>=2020&&clock.year<=2099&&clock.month>=1&&clock.month<=12&&clock.day>=1&&clock.day<=31&&clock.hour<24&&clock.minute<60&&clock.second<60;
    }
    update_value(REG_CLOCK_YEAR, static_cast<float>(clock.year), 0);
    update_value(REG_CLOCK_MONTH, static_cast<float>(clock.month), 0);
    update_value(REG_CLOCK_DAY, static_cast<float>(clock.day), 0);
    update_value(REG_CLOCK_HOUR, static_cast<float>(clock.hour), 0);
    update_value(REG_CLOCK_MINUTE, static_cast<float>(clock.minute), 0);
    update_value(REG_CLOCK_TIME, static_cast<float>(clock.hour) + static_cast<float>(clock.minute) / 100.0f, 0);
    update_value(REG_CLOCK_DATE, static_cast<float>(clock.day) + static_cast<float>(clock.month) / 100.0f, 0);
}

static void apply_uart_config(uart_port_t port, const String &serial_format);

static void start_uart_reader(void) {
    apply_uart_config(UART_NUM_1, g_comm_serial_format);
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, g_sniffer_mode ? UART_PIN_NO_CHANGE : GPIO_NUM_17, GPIO_NUM_16, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 2048, 0, 0, NULL, 0));

    xTaskCreate(
        [](void *) {
            uint8_t buffer[128];
            while (true) {
                size_t len = 0;
                const esp_err_t err = uart_get_buffered_data_len(UART_NUM_1, &len);
                if (err != ESP_OK || len == 0) {
                    vTaskDelay(pdMS_TO_TICKS(20));
                    continue;
                }

                const int read_len = uart_read_bytes(UART_NUM_1, buffer, std::min<size_t>(sizeof(buffer), len), pdMS_TO_TICKS(20));
                if (g_sniffer_mode && read_len > 0) {
                    append_sniffer_log("RX16", buffer, read_len);
                    continue;
                }
                for (int i = 0; i < read_len; ++i) {
                    g_parser.feed_message(buffer[i], [](const elesta::Message &message) {
                        switch (message.kind) {
                            case elesta::MessageKind::DataPoint:
                            case elesta::MessageKind::ShortReply:
                                update_reading(message.reading);
                                break;
                            case elesta::MessageKind::ClockDomain:
                                update_clock_domain(message.clock);
                                break;
                            case elesta::MessageKind::ScheduleDomain:
                            case elesta::MessageKind::ScheduleAck: {
                                std::lock_guard<std::mutex> lock(g_state_mutex);
                                auto &day = g_schedules[message.schedule_channel][message.schedule_day];
                                if (message.kind == elesta::MessageKind::ScheduleDomain) {
                                    day.points = message.schedule_points;
                                    ++day.revision;
                                } else {
                                    day.ack_status = message.schedule_status;
                                    ++day.ack_revision;
                                }
                                break;
                            }
                        }
                    });
                }
            }
        },
        "elesta_uart",
        4096,
        nullptr,
        5,
        nullptr);
}

static void start_sniffer_tx_reader(void) {
    apply_uart_config(UART_NUM_2, g_comm_serial_format);
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_2, UART_PIN_NO_CHANGE, GPIO_NUM_17, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_2, 2048, 0, 0, NULL, 0));

    xTaskCreate(
        [](void *) {
            uint8_t buffer[128];
            while (true) {
                size_t len = 0;
                const esp_err_t err = uart_get_buffered_data_len(UART_NUM_2, &len);
                if (err != ESP_OK || len == 0) {
                    vTaskDelay(pdMS_TO_TICKS(20));
                    continue;
                }
                const int read_len = uart_read_bytes(UART_NUM_2, buffer, std::min<size_t>(sizeof(buffer), len), pdMS_TO_TICKS(20));
                if (read_len > 0) {
                    append_sniffer_log("RX17", buffer, read_len);
                }
            }
        },
        "sniff_tx",
        4096,
        nullptr,
        5,
        nullptr);
}

static void request_registers_once(const uint16_t *registers, size_t count, const char *label) {
    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
    for (size_t i = 0; i < count; ++i) {
        const auto frame = elesta::read_request(registers[i]);
        uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
        ESP_LOGD(TAG, "Elesta TX %s register 0x%04X", label, registers[i]);
        vTaskDelay(pdMS_TO_TICKS(120));
    }
}

static void request_register_vector(const std::vector<uint16_t> &registers, const char *label) {
    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
    for (const uint16_t reg : registers) {
        const auto frame = elesta::read_request(reg);
        uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
        ESP_LOGD(TAG, "Elesta TX %s retry register 0x%04X", label, reg);
        vTaskDelay(pdMS_TO_TICKS(120));
    }
}

static bool send_pc_error_memory_clear() {
    const auto select_clear = elesta::write_parameter_request(0x012B, 0.0f);
    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);

    const int written = uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(select_clear.data()), select_clear.size());
    if (written != static_cast<int>(select_clear.size()) ||
        uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(1000)) != ESP_OK) {
        return false;
    }

    ESP_LOGI(TAG, "Elesta TX PC error-memory clear command sent");
    return true;
}

static size_t request_registers_with_retries(const uint16_t *registers, size_t count, const char *label);

static bool register_in_list(uint16_t reg, const uint16_t *registers, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (registers[i] == reg) {
            return true;
        }
    }
    return false;
}

static bool is_generic_writable_parameter(uint16_t reg) {
    if ((reg >= 0x003C && reg <= 0x003E) || (reg >= 0x0046 && reg <= 0x0049)) return true;
    switch (reg) {
        case 0x005A:  // +90 Applikation/Passwort
        case 0x005B:  // +91 Fehlerspeicher loeschen
        case 0x005C:  // +92 Aufheizprogramm
        case 0x005F:  // +95 Datum/Zaehler letzte Aenderung
        case 0x0060:  // +96 Lese-Passwort
        case 0x0061:  // +97 Schreib-Passwort
        case 0x00CB:  // +98 RDO-Typ
        case 0x00A4:  // Par. 164 nur lesbar
        case 0x00A5:  // Par. 165 nur lesbar
        case 0x0338:  // hergeleitete Register
        case 0x0339:
        case 0x0352:
        case 0x039D:
        case 0x039E:
        case 0x01F1:
        case 0x01CD:
        case 0x01F2:
        case 0x01F3:
        case 0x01F4:
        case 0x0212:
            return false;
        default:
            break;
    }
    if (reg == REG_SERVICE_99) {
        return true;
    }
    return register_in_list(reg, TECH1_REGISTERS, sizeof(TECH1_REGISTERS) / sizeof(TECH1_REGISTERS[0])) ||
           register_in_list(reg, TECH2_REGISTERS, sizeof(TECH2_REGISTERS) / sizeof(TECH2_REGISTERS[0]));
}

static bool read_request_body(httpd_req_t *req, String &body) {
    if (req->content_len == 0 || req->content_len > 160) {
        return false;
    }
    body.reserve(req->content_len + 1);
    char chunk[64];
    int remaining = req->content_len;
    while (remaining > 0) {
        const int received = httpd_req_recv(req, chunk, std::min<int>(remaining, sizeof(chunk)));
        if (received <= 0) {
            return false;
        }
        body.concat(chunk, received);
        remaining -= received;
    }
    return true;
}

static esp_err_t set_param_handler(httpd_req_t *req) {
    String body;
    if (!read_request_body(req, body)) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_request\"}");
    }

    String reg_text = form_value(body, "reg");
    String value_text = form_value(body, "value");
    reg_text.trim();
    value_text.trim();
    if (reg_text.startsWith("0x") || reg_text.startsWith("0X")) {
        reg_text = reg_text.substring(2);
    }

    char *reg_end = nullptr;
    const unsigned long reg_value = strtoul(reg_text.c_str(), &reg_end, 16);
    char *value_end = nullptr;
    const float value = strtof(value_text.c_str(), &value_end);
    if (reg_text.length() == 0 || reg_end == reg_text.c_str() || *reg_end != '\0' || reg_value > 0xFFFF ||
        value_text.length() == 0 || value_end == value_text.c_str() || *value_end != '\0' || !std::isfinite(value)) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_parameter\"}");
    }

    const uint16_t reg = static_cast<uint16_t>(reg_value);
    if (!is_generic_writable_parameter(reg)) {
        httpd_resp_set_status(req, "403 Forbidden");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"parameter_not_writable\"}");
    }

    const bool user_setpoint = (reg >= 0x003C && reg <= 0x003E) || (reg >= 0x0046 && reg <= 0x0049);
    if (user_setpoint && (value < 0.0f || value > (reg <= 0x003E ? 40.0f : 80.0f))) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_temperature\"}");
    }
    const auto frame = user_setpoint ? elesta::write_float_request(reg, value)
                                   : elesta::write_parameter_request(reg, value);
    {
        std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
        const int written = uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
        if (written != static_cast<int>(frame.size()) ||
            uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(1000)) != ESP_OK) {
            httpd_resp_set_status(req, "500 Internal Server Error");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"uart_write_failed\"}");
        }
    }

    ESP_LOGI(TAG, "Elesta TX parameter 0x%04X value %.2f", reg, value);
    const size_t missing = request_registers_with_retries(&reg, 1, "param-write-verify");
    httpd_resp_set_type(req, "application/json");
    char response[80];
    snprintf(response, sizeof(response), "{\"ok\":true,\"reg\":\"0x%04X\",\"missing\":%u}", reg, static_cast<unsigned>(missing));
    return httpd_resp_sendstr(req, response);
}

static esp_err_t set_display_1_handler(httpd_req_t *req) {
    if (req->content_len == 0 || req->content_len > 128) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_request_size\"}");
    }

    String body;
    body.reserve(req->content_len + 1);
    char chunk[64];
    int remaining = req->content_len;
    while (remaining > 0) {
        const int received = httpd_req_recv(req, chunk, std::min<int>(remaining, sizeof(chunk)));
        if (received <= 0) {
            return ESP_FAIL;
        }
        body.concat(chunk, received);
        remaining -= received;
    }

    String value_text = form_value(body, "value");
    value_text.trim();
    char *end = nullptr;
    const long value = strtol(value_text.c_str(), &end, 10);
    if (value_text.length() == 0 || end == value_text.c_str() || *end != '\0' ||
        value < -99 || value > 199) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_value\"}");
    }

    const auto frame = elesta::write_parameter_request(REG_DISPLAY_1, static_cast<float>(value));
    {
        std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
        const int written = uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
        if (written != static_cast<int>(frame.size()) ||
            uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(1000)) != ESP_OK) {
            httpd_resp_set_status(req, "500 Internal Server Error");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"uart_write_failed\"}");
        }
    }

    ESP_LOGI(TAG, "Elesta TX Par. 130 display 1 value %ld", value);
    const size_t missing = request_registers_with_retries(&REG_DISPLAY_1, 1, "display-1-verify");
    httpd_resp_set_type(req, "application/json");
    char response[64];
    snprintf(response, sizeof(response), "{\"ok\":true,\"missing\":%u}", static_cast<unsigned>(missing));
    return httpd_resp_sendstr(req, response);
}

static esp_err_t set_ww_pump_postrun_handler(httpd_req_t *req) {
    if (req->content_len == 0 || req->content_len > 128) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_request_size\"}");
    }

    String body;
    body.reserve(req->content_len + 1);
    char chunk[64];
    int remaining = req->content_len;
    while (remaining > 0) {
        const int received = httpd_req_recv(req, chunk, std::min<int>(remaining, sizeof(chunk)));
        if (received <= 0) {
            return ESP_FAIL;
        }
        body.concat(chunk, received);
        remaining -= received;
    }

    String minutes_text = form_value(body, "minutes");
    minutes_text.trim();
    char *end = nullptr;
    const float minutes = strtof(minutes_text.c_str(), &end);
    if (minutes_text.length() == 0 || end == minutes_text.c_str() || *end != '\0' ||
        !std::isfinite(minutes) || minutes < 0.0f || minutes > 10.0f) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_minutes\"}");
    }

    const auto frame = elesta::write_parameter_request(REG_WW_PUMP_POSTRUN, minutes);
    {
        std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
        const int written = uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
        if (written != static_cast<int>(frame.size()) ||
            uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(1000)) != ESP_OK) {
            httpd_resp_set_status(req, "500 Internal Server Error");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"uart_write_failed\"}");
        }
    }

    ESP_LOGI(TAG, "Elesta TX Par. 197 WW pump post-run %.1f min", minutes);
    const size_t missing = request_registers_with_retries(&REG_WW_PUMP_POSTRUN, 1, "ww-pump-postrun-verify");
    httpd_resp_set_type(req, "application/json");
    char response[64];
    snprintf(response, sizeof(response), "{\"ok\":true,\"missing\":%u}", static_cast<unsigned>(missing));
    return httpd_resp_sendstr(req, response);
}

static void set_controller_clock(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute) {
    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
    const auto write_frame = elesta::clock_domain_write_request(year, month, day, hour, minute, 0);
    uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(write_frame.data()), write_frame.size());
    ESP_LOGI(TAG, "Elesta TX clock domain write %04u-%02u-%02u %02u:%02u:00", year, month, day, hour, minute);
    vTaskDelay(pdMS_TO_TICKS(240));
    const auto read_frame = elesta::clock_domain_read_request();
    uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(read_frame.data()), read_frame.size());
    ESP_LOGD(TAG, "Elesta TX clock domain verify");
}

static void reset_register_values(const uint16_t *registers, size_t count) {
    std::lock_guard<std::mutex> lock(g_state_mutex);
    for (size_t i = 0; i < count; ++i) {
        for (size_t entryIndex = 0; entryIndex < g_state.registerValueCount; ++entryIndex) {
            auto &entry = g_state.registerValues[entryIndex];
            if (entry.reg == registers[i]) {
                entry.value = NAN;
                entry.seen = false;
                entry.hasValue = false;
                entry.status = 0;
                break;
            }
        }
    }
}

static std::vector<uint16_t> missing_registers(const uint16_t *registers, size_t count) {
    std::vector<uint16_t> missing;
    std::lock_guard<std::mutex> lock(g_state_mutex);
    for (size_t i = 0; i < count; ++i) {
        bool has_value = false;
        for (size_t entryIndex = 0; entryIndex < g_state.registerValueCount; ++entryIndex) {
            const auto &entry = g_state.registerValues[entryIndex];
            if (entry.reg == registers[i]) {
                has_value = entry.hasValue;
                break;
            }
        }
        if (!has_value) {
            missing.push_back(registers[i]);
        }
    }
    return missing;
}

static size_t request_registers_with_retries(const uint16_t *registers, size_t count, const char *label) {
    reset_register_values(registers, count);
    request_registers_once(registers, count, label);
    vTaskDelay(pdMS_TO_TICKS(350));

    std::vector<uint16_t> missing = missing_registers(registers, count);
    for (uint8_t attempt = 1; attempt <= 3 && !missing.empty(); ++attempt) {
        ESP_LOGI(TAG, "Elesta %s retry %u missing=%u", label, attempt, static_cast<unsigned>(missing.size()));
        request_register_vector(missing, label);
        vTaskDelay(pdMS_TO_TICKS(350));
        missing = missing_registers(registers, count);
    }
    return missing.size();
}

static void start_elesta_poll(void) {
    xTaskCreate(
        [](void *) {
            size_t slowIndex = 0;
            while (true) {
                {
                    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
                    for (const uint16_t reg : FAST_REGISTERS) {
                        const auto frame = elesta::read_request(reg);
                        uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
                        ESP_LOGD(TAG, "Elesta TX dynamic register 0x%04X", reg);
                        vTaskDelay(pdMS_TO_TICKS(90));
                    }

                    for (uint8_t i = 0; i < SLOW_REGISTERS_PER_CYCLE; ++i) {
                        const uint16_t slowReg = SLOW_REGISTERS[slowIndex];
                        slowIndex = (slowIndex + 1) % (sizeof(SLOW_REGISTERS) / sizeof(SLOW_REGISTERS[0]));
                        const auto frame = elesta::read_request(slowReg);
                        uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
                        ESP_LOGD(TAG, "Elesta TX dynamic slow register 0x%04X", slowReg);
                        vTaskDelay(pdMS_TO_TICKS(120));
                    }
                }

                vTaskDelay(pdMS_TO_TICKS(450));
            }
        },
        "elesta_poll",
        4096,
        nullptr,
        4,
        nullptr);
}

static void wifi_start(void) {
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false); // Favor response latency over modem power saving.
    WiFi.setHostname("esp32-elesta-web");
    WiFi.softAP("ESP32-Elesta-Web", AP_PASSWORD);
    g_ap_started_ms = millis();
    g_ap_running = true;

    g_preferences.begin("wifi", false);
    String ssid = g_preferences.getString("ssid", WIFI_SSID);
    String password = g_preferences.getString("pass", WIFI_PASSWORD);
    g_comm_protocol = DEFAULT_COMM_PROTOCOL;
    g_comm_serial_format = g_preferences.getString("serialFormat", DEFAULT_COMM_SERIAL_FORMAT);
    g_comm_frame_format = DEFAULT_COMM_FRAME_FORMAT;
    g_comm_command_format = DEFAULT_COMM_COMMAND_FORMAT;

    if (ssid.length() > 0) {
        ESP_LOGI(TAG, "Connecting WiFi SSID=%s", ssid.c_str());
        WiFi.begin(ssid.c_str(), password.c_str());
        const uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
            delay(250);
        }
    } else {
        ESP_LOGW(TAG, "No WiFi credentials configured; fallback AP is active");
    }

    if (WiFi.status() == WL_CONNECTED) {
        g_wifi_was_connected = true;
        ESP_LOGI(TAG, "WiFi connected: hostname=esp32-elesta-web ip=%s", WiFi.localIP().toString().c_str());
    } else {
        g_wifi_lost_ms = millis();
        ESP_LOGW(TAG, "WiFi connection timed out; fallback AP is active");
    }

    ESP_LOGI(TAG, "Fallback AP active: SSID=ESP32-Elesta-Web ip=%s", WiFi.softAPIP().toString().c_str());
}

static void handle_ap_timeout(void) {
    const bool wifi_connected = WiFi.status() == WL_CONNECTED;

    if (wifi_connected) {
        g_wifi_was_connected = true;
        g_wifi_lost_ms = 0;
        if (!g_ap_running) {
            WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false); // Favor response latency over modem power saving.
            WiFi.softAP("ESP32-Elesta-Web", AP_PASSWORD);
            g_ap_started_ms = millis();
            g_ap_running = true;
            ESP_LOGI(TAG, "Fallback AP restored while WiFi station is connected: SSID=ESP32-Elesta-Web ip=%s",
                     WiFi.softAPIP().toString().c_str());
        }
        return;
    }

    if (g_wifi_was_connected && g_wifi_lost_ms == 0) {
        g_wifi_lost_ms = millis();
        ESP_LOGW(TAG, "WiFi connection lost; fallback AP remains active");
    }

    if (!g_ap_running && g_wifi_lost_ms != 0 &&
        millis() - g_wifi_lost_ms >= WIFI_RECONNECT_AP_DELAY_MS) {
        WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false); // Favor response latency over modem power saving.
        WiFi.softAP("ESP32-Elesta-Web", AP_PASSWORD);
        g_ap_started_ms = millis();
        g_ap_running = true;
        ESP_LOGW(TAG, "Fallback AP restarted after WiFi timeout: SSID=ESP32-Elesta-Web ip=%s", WiFi.softAPIP().toString().c_str());
    }
}

static void start_ota(void) {
    ArduinoOTA.setHostname("esp32-elesta-web");
#ifdef OTA_PASSWORD
    ArduinoOTA.setPassword(OTA_PASSWORD);
#endif

    ArduinoOTA.onStart([]() {
        if (ArduinoOTA.getCommand() == U_SPIFFS) {
            LittleFS.end();
        }
        ESP_LOGI(TAG, "OTA update started");
    });
    ArduinoOTA.onEnd([]() {
        ESP_LOGI(TAG, "OTA update finished");
    });
    ArduinoOTA.onError([](ota_error_t error) {
        ESP_LOGE(TAG, "OTA error: %u", error);
    });

    ArduinoOTA.begin();
    ESP_LOGI(TAG, "OTA ready: configured hostname");
}

static esp_err_t read_tech_handler(httpd_req_t *req) {
    char query[32] = {};
    char tab[8] = {};
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        httpd_query_key_value(query, "tab", tab, sizeof(tab));
    }

    size_t missing = 0;
    if (strcmp(tab, "tech2") == 0) {
        missing = request_registers_with_retries(TECH2_REGISTERS, sizeof(TECH2_REGISTERS) / sizeof(TECH2_REGISTERS[0]), "tech2");
    } else {
        missing = request_registers_with_retries(TECH1_REGISTERS, sizeof(TECH1_REGISTERS) / sizeof(TECH1_REGISTERS[0]), "tech1");
    }

    httpd_resp_set_type(req, "application/json");
    char body[64];
    snprintf(body, sizeof(body), "{\"ok\":true,\"missing\":%u}", static_cast<unsigned>(missing));
    return httpd_resp_sendstr(req, body);
}

static esp_err_t read_errors_handler(httpd_req_t *req) {
    request_registers_once(ERROR_REGISTERS, sizeof(ERROR_REGISTERS) / sizeof(ERROR_REGISTERS[0]), "errors");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t clear_error_memory_pc_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    if (!send_pc_error_memory_clear()) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"uart_write_failed\"}");
    }
    return httpd_resp_sendstr(req, "{\"ok\":true,\"confirmed\":false}");
}

static esp_err_t service_points_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    String body = "{\"points\":[";
    for (size_t i = 0; i < SERVICE_POINT_COUNT; ++i) {
        char item[420];
        const auto &point = SERVICE_POINTS[i];
        elesta::Reading reading{};
        bool seen;
        uint32_t read_ms;
        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            reading = g_service_values[i]; seen = g_service_seen[i]; read_ms = g_service_read_ms[i];
        }
        char number[48] = "null", raw[16] = "null", status[10] = "null";
        if (seen) {
            if (std::isfinite(reading.value)) snprintf(number, sizeof(number), "%.9g", static_cast<double>(reading.value));
            snprintf(raw, sizeof(raw), "\"0x%08lX\"", static_cast<unsigned long>(reading.payload));
            snprintf(status, sizeof(status), "\"0x%02X\"", reading.status);
        }
        snprintf(item, sizeof(item), "%s{\"index\":%u,\"route\":\"0x%02X\",\"reg\":\"0x%04X\",\"label\":\"%s\",\"seen\":%s,\"value\":%s,\"status\":%s,\"raw\":%s,\"readAtUptimeMs\":%lu}",
            i ? "," : "", static_cast<unsigned>(i), point.route, point.reg, point.label,
            seen ? "true" : "false", number, status, raw, static_cast<unsigned long>(read_ms));
        body += item;
    }
    body += "]}";
    return httpd_resp_sendstr(req, body.c_str());
}

static esp_err_t schedules_snapshot_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    String body = "{\"channels\":[";
    ScheduleDay snapshot[2][7];
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        for (unsigned channel = 0; channel < 2; ++channel)
            for (unsigned day = 0; day < 7; ++day) snapshot[channel][day] = g_schedules[channel][day];
    }
    for (unsigned channel = 0; channel < 2; ++channel) {
        body += channel ? ",{\"name\":\"zone1\",\"route\":\"0x01\",\"days\":[" :
            "{\"name\":\"ww\",\"route\":\"0x00\",\"days\":[";
        for (unsigned day = 0; day < 7; ++day) {
            const auto &entry = snapshot[channel][day];
            char item[160];
            snprintf(item, sizeof(item), "%s{\"day\":%u,\"seen\":%s,\"points\":", day ? "," : "", day,
                entry.revision ? "true" : "false");
            body += item;
            if (!entry.revision) body += "null";
            else {
                snprintf(item, sizeof(item), "[%u,%u,%u,%u,%u,%u]", entry.points[0],entry.points[1],
                    entry.points[2],entry.points[3],entry.points[4],entry.points[5]);
                body += item;
            }
            body += "}";
        }
        body += "]}";
    }
    body += "]}";
    return httpd_resp_sendstr(req, body.c_str());
}

static esp_err_t service_point_read_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (g_sniffer_mode) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"sniffer_mode\"}");
    }
    char text[8] = {};
    char *end = nullptr;
    if (!query_value(req, "index", text, sizeof(text)) || !text[0]) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_index\"}");
    }
    const unsigned long index = strtoul(text, &end, 10);
    if (*end || index >= SERVICE_POINT_COUNT) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_index\"}");
    }
    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
    uint32_t revision;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_service_target = static_cast<int>(index);
        revision = g_service_revision;
    }
    const auto &point = SERVICE_POINTS[index];
    const auto frame = elesta::request_frame(static_cast<elesta::Route>(point.route),
        std::array<uint8_t, 3>{0x32, static_cast<uint8_t>(point.reg >> 8), static_cast<uint8_t>(point.reg)});
    bool received = false, transmitted = true;
    elesta::Reading result{};
    for (unsigned attempt = 0; attempt < 2 && !received; ++attempt) {
        transmitted = uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size()) ==
            static_cast<int>(frame.size()) && uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(1000)) == ESP_OK;
        if (!transmitted) break;
        for (unsigned tick = 0; tick < 75; ++tick) {
            vTaskDelay(pdMS_TO_TICKS(20));
            std::lock_guard<std::mutex> lock(g_state_mutex);
            if (g_service_revision != revision) {
                result = g_service_reading;
                received = true;
                break;
            }
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_service_target = -1;
    }
    if (!received) {
        httpd_resp_set_status(req, "502 Bad Gateway");
        return httpd_resp_sendstr(req, transmitted ? "{\"ok\":false,\"error\":\"read_timeout\"}" :
            "{\"ok\":false,\"error\":\"uart_write_failed\"}");
    }
    char number[48] = "null";
    if (std::isfinite(result.value)) snprintf(number, sizeof(number), "%.9g", static_cast<double>(result.value));
    char body[240];
    snprintf(body, sizeof(body), "{\"ok\":true,\"index\":%u,\"value\":%s,\"status\":\"0x%02X\",\"raw\":\"0x%08lX\",\"special\":%s,\"shortReply\":%s}",
        static_cast<unsigned>(index), number, result.status, static_cast<unsigned long>(result.payload),
        result.payload == 0x43A3D5C3 ? "true" : "false", std::isfinite(result.value) ? "false" : "true");
    return httpd_resp_sendstr(req, body);
}

static esp_err_t status_history_handler(httpd_req_t *req) {
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    if(req->method == HTTP_POST) {
        String body;
        if(req->content_len <= 0 || req->content_len > 4096) {
            httpd_resp_set_status(req,"400 Bad Request");
            return httpd_resp_sendstr(req,"{\"ok\":false}");
        }
        char chunk[128];int remaining=req->content_len;
        while(remaining>0){const int received=httpd_req_recv(req,chunk,std::min<int>(remaining,sizeof(chunk)));if(received<=0)return ESP_FAIL;body.concat(chunk,received);remaining-=received;}
        const String action = form_value(body,"action");
        bool ok;
        if(action == "clear") {
            std::lock_guard<std::mutex> lock(g_history_mutex);
            const bool old_ok = !LittleFS.exists(STATUS_HISTORY_OLD_PATH) || LittleFS.remove(STATUS_HISTORY_OLD_PATH);
            const bool current_ok = !LittleFS.exists(STATUS_HISTORY_PATH) || LittleFS.remove(STATUS_HISTORY_PATH);
            ok = old_ok && current_ok;
        } else {
            const String source=form_value(body,"source"), message=form_value(body,"message"), time=form_value(body,"time");
            ok = source.length()>0 && source.length()<=32 && message.length()>0 && message.length()<=768 && time.length()<=40 &&
                append_status_history(source,message,form_value(body,"error")=="1",time);
        }
        httpd_resp_set_type(req,"application/json");
        if(!ok)httpd_resp_set_status(req,"500 Internal Server Error");
        return httpd_resp_sendstr(req,ok?"{\"ok\":true}":"{\"ok\":false}");
    }
    httpd_resp_set_type(req,"application/x-ndjson");
    std::lock_guard<std::mutex> lock(g_history_mutex);
    for(const char *path : {STATUS_HISTORY_OLD_PATH,STATUS_HISTORY_PATH}) {
        File file=LittleFS.open(path,"r");
        if(!file)continue;
        char buffer[512];
        while(file.available()) {
            const size_t size=file.readBytes(buffer,sizeof(buffer));
            const esp_err_t result=httpd_resp_send_chunk(req,buffer,size);
            if(result!=ESP_OK){file.close();return result;}
        }
        file.close();
        httpd_resp_send_chunk(req,"\n",1);
    }
    return httpd_resp_send_chunk(req,nullptr,0);
}

static esp_err_t backup_credentials_handler(httpd_req_t *req) {
    String body = "{\"wifiSsid\":\"";
    body += json_escape(g_preferences.getString("ssid", WIFI_SSID));
    body += "\",\"wifiPassword\":\"";
    body += json_escape(g_preferences.getString("pass", WIFI_PASSWORD));
    body += "\",\"sniffer\":";
    body += g_preferences.getBool("sniff", false) ? "true" : "false";
    {
        std::lock_guard<std::mutex> lock(g_mqtt_config_mutex);
        const bool pending = g_mqtt_config_pending.load();
        body += ",\"mqttBroker\":\"";
        body += json_escape(pending ? g_mqtt_pending_broker : g_mqtt_broker);
        body += "\",\"mqttPort\":";
        body += String(pending ? g_mqtt_pending_port : g_mqtt_port);
        body += ",\"mqttUsername\":\"";
        body += json_escape(pending ? g_mqtt_pending_user : g_mqtt_user);
        body += "\",\"mqttPassword\":\"";
        body += json_escape(pending ? g_mqtt_pending_password : g_mqtt_password);
    }
    body += "\"}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body.c_str());
}

static esp_err_t restore_network_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (req->content_len == 0 || req->content_len > 2048) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_size\"}");
    }
    String body;
    char chunk[128];
    int remaining = req->content_len;
    while (remaining > 0) {
        const int received = httpd_req_recv(req, chunk, std::min<int>(remaining, sizeof(chunk)));
        if (received <= 0) return ESP_FAIL;
        body.concat(chunk, received); remaining -= received;
    }
    const String ssid = form_value(body, "wifiSsid"), wifi_password = form_value(body, "wifiPassword");
    const String broker = form_value(body, "mqttBroker"), username = form_value(body, "mqttUsername");
    const String password = form_value(body, "mqttPassword"), port_text = form_value(body, "mqttPort");
    const String sniff = form_value(body, "sniffer"), reboot = form_value(body, "reboot");
    char *end = nullptr;
    const unsigned long port = strtoul(port_text.c_str(), &end, 10);
    if (ssid.length() > 63 || wifi_password.length() > 63 || broker.length() > 63 ||
        username.length() > 63 || password.length() > 127 || port_text.length() == 0 || *end || port < 1 || port > 65535 ||
        (sniff != "0" && sniff != "1") || (reboot != "0" && reboot != "1")) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_network_settings\"}");
    }
    g_preferences.putString("ssid", ssid); g_preferences.putString("pass", wifi_password);
    g_preferences.putString("mqtt_host", broker); g_preferences.putUShort("mqtt_port", static_cast<uint16_t>(port));
    g_preferences.putString("mqtt_user", username); g_preferences.putString("mqtt_pass", password);
    g_preferences.putBool("sniff", sniff == "1");
    const bool stored = g_preferences.getString("ssid") == ssid && g_preferences.getString("pass") == wifi_password &&
        g_preferences.getString("mqtt_host") == broker && g_preferences.getString("mqtt_user") == username &&
        g_preferences.getString("mqtt_pass") == password && g_preferences.getUShort("mqtt_port") == port &&
        g_preferences.getBool("sniff") == (sniff == "1");
    if (!stored) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"network_storage_failed\"}");
    }
    {
        std::lock_guard<std::mutex> lock(g_mqtt_config_mutex);
        g_mqtt_pending_broker = broker; g_mqtt_pending_port = static_cast<uint16_t>(port);
        g_mqtt_pending_user = username; g_mqtt_pending_password = password;
        g_mqtt_config_pending.store(true);
    }
    const esp_err_t result = httpd_resp_sendstr(req, reboot == "1" ?
        "{\"ok\":true,\"verified\":true,\"restarting\":true}" : "{\"ok\":true,\"verified\":true,\"restarting\":false}");
    if (reboot == "1") { delay(500); ESP.restart(); }
    return result;
}

static esp_err_t read_change_counters_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    if (g_sniffer_mode) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"sniffer_mode\"}");
    }
    const uint16_t registers[] = {REG_PARAMETER_CHANGE_COUNT, REG_SERVICE_95};
    const size_t missing = request_registers_with_retries(registers, 2, "parameter-changes");
    String response = "{\"ok\":true,\"missing\":";
    response += static_cast<unsigned>(missing);
    response += "}";
    return httpd_resp_sendstr(req, response.c_str());
}

static esp_err_t read_setpoints_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    if (g_sniffer_mode) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"sniffer_mode\"}");
    }
    const uint16_t registers[] = {REG_VORLAUF_SOLL,REG_PUFFER_SOLL_DISPLAY,REG_WW_SOLL_DISPLAY,
        0x0288,0x014B,0x003C,0x003D,0x003E,0x0046,0x0047,0x0048,0x0049,
        0x0078,0x0079,0x0158,0x0159};
    const size_t missing = request_registers_with_retries(registers, sizeof(registers) / sizeof(registers[0]), "setpoints");
    String response = "{\"ok\":true,\"missing\":";
    response += static_cast<unsigned>(missing);
    response += "}";
    return httpd_resp_sendstr(req, response.c_str());
}

static esp_err_t ww_schedule_handler(httpd_req_t *req) {
    const uint8_t channel = strncmp(req->uri, "/api/zone1-schedule", 19) == 0 ? 1 : 0;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (g_sniffer_mode) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"sniffer_mode\"}");
    }
    char day_text[4] = {};
    if (!query_value(req, "day", day_text, sizeof(day_text)) ||
        strlen(day_text) != 1 || day_text[0] < '0' || day_text[0] > '6') {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_day\"}");
    }
    const uint8_t index = day_text[0] - '0';
    std::array<uint8_t, 6> wanted{};
    if (req->method == HTTP_POST) {
        String body;
        if (req->content_len != 12 || !read_request_body(req, body) || body.length() != 12) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_points\"}");
        }
        for (size_t i = 0; i < 6; ++i) {
            const String part = body.substring(i * 2, i * 2 + 2);
            char *end = nullptr;
            if (!isxdigit(part[0]) || !isxdigit(part[1])) {
                httpd_resp_set_status(req, "400 Bad Request");
                return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_points\"}");
            }
            wanted[i] = static_cast<uint8_t>(strtoul(part.c_str(), &end, 16));
        }
        if (!elesta::valid_schedule(wanted)) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_times\"}");
        }
    }
    // Refresh the setting that determines whether the WW schedule is effective.
    if (req->method == HTTP_GET && channel == 0 && index == 0) {
        const uint16_t registers[] = {0x00AF, 0x0048};
        request_registers_with_retries(registers, 2, "ww-schedule-settings");
    }
    // Keep other UART requests out until the response and read-back have arrived.
    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
    auto snapshot = [&]() {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        return g_schedules[channel][index];
    };
    auto transmit = [&](const uint8_t *data, size_t size) {
        return uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(data), size) ==
                   static_cast<int>(size) &&
               uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(1000)) == ESP_OK;
    };
    auto failure = [&](const char *error) {
        ESP_LOGW(TAG, "Schedule channel %u day %u failed: %s", channel, index + 1, error);
        httpd_resp_set_status(req, "502 Bad Gateway");
        String response = "{\"ok\":false,\"error\":\"";
        response += error;
        response += "\"}";
        return httpd_resp_sendstr(req, response.c_str());
    };
    if (req->method == HTTP_POST) {
        const auto before = snapshot();
        const auto write_frame = elesta::schedule_write_request(channel, index, wanted);
        if (!transmit(write_frame.data(), write_frame.size())) return failure("uart_write_failed");
        for (int n = 0; n < 50 && snapshot().ack_revision == before.ack_revision; ++n)
            vTaskDelay(pdMS_TO_TICKS(20));
        const auto ack = snapshot();
        if (ack.ack_revision == before.ack_revision) return failure("ack_timeout");
        if (ack.ack_status != 0) return failure("controller_rejected");
    }
    const auto before = snapshot();
    const auto read_frame = elesta::schedule_read_request(channel, index);
    for (unsigned attempt = 0; attempt < 3 && snapshot().revision == before.revision; ++attempt) {
        ESP_LOGI(TAG, "Schedule channel %u read day %u attempt %u", channel, index + 1, attempt + 1);
        if (!transmit(read_frame.data(), read_frame.size())) return failure("uart_write_failed");
        for (int n = 0; n < 75 && snapshot().revision == before.revision; ++n)
            vTaskDelay(pdMS_TO_TICKS(20));
    }
    const auto result = snapshot();
    if (result.revision == before.revision) return failure("read_timeout");
    if (!elesta::valid_schedule(result.points)) return failure("unsupported_times");
    if (req->method == HTTP_POST && result.points != wanted) return failure("verify_mismatch");
    char response[100];
    snprintf(response, sizeof(response),
        "{\"ok\":true,\"day\":%u,\"points\":[%u,%u,%u,%u,%u,%u]}", index,
        result.points[0], result.points[1], result.points[2], result.points[3], result.points[4], result.points[5]);
    return httpd_resp_sendstr(req, response);
}

static esp_err_t read_clock_handler(httpd_req_t *req) {
    {
        std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);
        const auto frame = elesta::clock_domain_read_request();
        uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
        vTaskDelay(pdMS_TO_TICKS(160));
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t set_clock_handler(httpd_req_t *req) {
    char year_text[8] = {};
    char month_text[4] = {};
    char day_text[4] = {};
    char hour_text[4] = {};
    char minute_text[4] = {};
    if (!query_value(req, "year", year_text, sizeof(year_text)) ||
        !query_value(req, "month", month_text, sizeof(month_text)) ||
        !query_value(req, "day", day_text, sizeof(day_text)) ||
        !query_value(req, "hour", hour_text, sizeof(hour_text)) ||
        !query_value(req, "minute", minute_text, sizeof(minute_text))) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"missing_parameters\"}");
    }

    const int year = atoi(year_text);
    const int month = atoi(month_text);
    const int day = atoi(day_text);
    const int hour = atoi(hour_text);
    const int minute = atoi(minute_text);
    if (year < 2020 || year > 2099 || month < 1 || month > 12 ||
        day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_datetime\"}");
    }

    set_controller_clock(static_cast<uint16_t>(year), static_cast<uint8_t>(month),
                         static_cast<uint8_t>(day), static_cast<uint8_t>(hour),
                         static_cast<uint8_t>(minute));
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t read_service_handler(httpd_req_t *req) {
    reset_register_values(SERVICE_REGISTERS, sizeof(SERVICE_REGISTERS) / sizeof(SERVICE_REGISTERS[0]));
    request_registers_once(SERVICE_REGISTERS, sizeof(SERVICE_REGISTERS) / sizeof(SERVICE_REGISTERS[0]), "service");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t read_io_handler(httpd_req_t *req) {
    reset_register_values(IO_REGISTERS, sizeof(IO_REGISTERS) / sizeof(IO_REGISTERS[0]));
    request_registers_once(IO_REGISTERS, sizeof(IO_REGISTERS) / sizeof(IO_REGISTERS[0]), "io");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static bool parse_serial_format(const String &value,
                               uint32_t &baud_rate,
                               uart_word_length_t &data_bits,
                               uart_parity_t &parity,
                               uart_stop_bits_t &stop_bits) {
    String serial = value;
    serial.trim();
    if (serial.length() == 0) {
        return false;
    }

    const int space_index = serial.indexOf(' ');
    if (space_index <= 0 || space_index == serial.length() - 1) {
        return false;
    }

    const String baud_text = serial.substring(0, space_index);
    const String mode_text = serial.substring(space_index + 1);
    if (baud_text.length() == 0 || mode_text.length() < 3) {
        return false;
    }

    baud_rate = static_cast<uint32_t>(baud_text.toInt());
    if (baud_rate == 0) {
        return false;
    }

    const char data_char = mode_text.charAt(0);
    const char parity_char = mode_text.charAt(1);
    const char stop_char = mode_text.charAt(2);

    switch (data_char) {
        case '5': data_bits = UART_DATA_5_BITS; break;
        case '6': data_bits = UART_DATA_6_BITS; break;
        case '7': data_bits = UART_DATA_7_BITS; break;
        case '8': data_bits = UART_DATA_8_BITS; break;
        default: return false;
    }

    switch (parity_char) {
        case 'N': parity = UART_PARITY_DISABLE; break;
        case 'E': parity = UART_PARITY_EVEN; break;
        case 'O': parity = UART_PARITY_ODD; break;
        default: return false;
    }

    switch (stop_char) {
        case '1': stop_bits = UART_STOP_BITS_1; break;
        case '2': stop_bits = UART_STOP_BITS_2; break;
        default: return false;
    }

    return true;
}

static void apply_uart_config(uart_port_t port, const String &serial_format) {
    uint32_t baud_rate = 9600;
    uart_word_length_t data_bits = UART_DATA_8_BITS;
    uart_parity_t parity = UART_PARITY_DISABLE;
    uart_stop_bits_t stop_bits = UART_STOP_BITS_1;

    if (!parse_serial_format(serial_format, baud_rate, data_bits, parity, stop_bits)) {
        ESP_LOGW(TAG, "Invalid serial format '%s'; falling back to 9600 8N1", serial_format.c_str());
    }

    uart_config_t uart_config = {
        .baud_rate = static_cast<int>(baud_rate),
        .data_bits = data_bits,
        .parity = parity,
        .stop_bits = stop_bits,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .rx_flow_ctrl_thresh = 0,
        .source_clk = UART_SCLK_APB,
    };

    ESP_ERROR_CHECK(uart_param_config(port, &uart_config));
}

static bool set_controller_baud_rate(uint32_t baud_rate) {
    const String serial_format = String(static_cast<unsigned long>(baud_rate)) + " 8N1";
    const float parameter_value = baud_rate == 19200 ? 9200.0f : static_cast<float>(baud_rate);
    const auto frame = elesta::write_parameter_request(REG_BAUD_RATE, parameter_value);
    std::lock_guard<std::mutex> tx_lock(g_uart_tx_mutex);

    const int written = uart_write_bytes(UART_NUM_1, reinterpret_cast<const char *>(frame.data()), frame.size());
    if (written != static_cast<int>(frame.size()) ||
        uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(1000)) != ESP_OK) {
        return false;
    }

    vTaskDelay(pdMS_TO_TICKS(200));
    apply_uart_config(UART_NUM_1, serial_format);
    apply_uart_config(UART_NUM_2, serial_format);
    uart_flush_input(UART_NUM_1);
    return true;
}

static esp_err_t communication_config_handler(httpd_req_t *req) {
    String body;
    body.reserve(256);
    body = "{\"protocol\":\"";
    body += json_escape(g_comm_protocol);
    body += "\",\"serialFormat\":\"";
    body += json_escape(g_comm_serial_format);
    body += "\",\"frameFormat\":\"";
    body += json_escape(g_comm_frame_format);
    body += "\",\"commandFormat\":\"";
    body += json_escape(g_comm_command_format);
    body += "\"}";

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_send(req, body.c_str(), body.length());
}

static esp_err_t communication_config_save_handler(httpd_req_t *req) {
    if (req->content_len == 0 || req->content_len > 1024) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_request_size\"}");
    }

    String body;
    body.reserve(req->content_len + 1);
    char chunk[128];
    int remaining = req->content_len;
    while (remaining > 0) {
        const int received = httpd_req_recv(req, chunk, std::min<int>(remaining, sizeof(chunk)));
        if (received <= 0) {
            return ESP_FAIL;
        }
        body.concat(chunk, received);
        remaining -= received;
    }

    String baud_rate_text = form_value(body, "baudRate");
    baud_rate_text.trim();
    long requested_baud_rate = 0;
    String serialFormat = g_comm_serial_format;
    if (baud_rate_text.length() > 0) {
        const long baud_rate = baud_rate_text.toInt();
        if (String(baud_rate) != baud_rate_text ||
            (baud_rate != 600 && baud_rate != 1200 && baud_rate != 2400 &&
             baud_rate != 4800 && baud_rate != 9600 && baud_rate != 19200)) {
            httpd_resp_set_status(req, "400 Bad Request");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_baud_rate\"}");
        }
        requested_baud_rate = baud_rate;
        serialFormat = String(baud_rate) + " 8N1";
    }

    if (requested_baud_rate == 0) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"missing_baud_rate\"}");
    }

    if (g_preferences.putString("serialFormat", serialFormat) == 0) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"storage_failed\"}");
    }

    if (!set_controller_baud_rate(static_cast<uint32_t>(requested_baud_rate))) {
        g_preferences.putString("serialFormat", g_comm_serial_format);
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"baud_rate_write_failed\"}");
    }

    g_comm_protocol = DEFAULT_COMM_PROTOCOL;
    g_comm_serial_format = serialFormat;
    g_comm_frame_format = DEFAULT_COMM_FRAME_FORMAT;
    g_comm_command_format = DEFAULT_COMM_COMMAND_FORMAT;

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_sendstr(req, "{\"ok\":true}\n");
}

static esp_err_t mqtt_config_handler(httpd_req_t *req) {
    String broker;
    String username;
    uint16_t port = 1883;
    bool passwordSet = false;
    {
        std::lock_guard<std::mutex> lock(g_mqtt_config_mutex);
        const bool pending = g_mqtt_config_pending.load();
        broker = pending ? g_mqtt_pending_broker : g_mqtt_broker;
        port = pending ? g_mqtt_pending_port : g_mqtt_port;
        username = pending ? g_mqtt_pending_user : g_mqtt_user;
        passwordSet = (pending ? g_mqtt_pending_password : g_mqtt_password).length() > 0;
    }

    String body;
    body.reserve(256);
    body = "{\"broker\":\"";
    body += json_escape(broker);
    body += "\",\"port\":";
    body += String(static_cast<unsigned int>(port));
    body += ",\"username\":\"";
    body += json_escape(username);
    body += "\",\"passwordSet\":";
    body += passwordSet ? "true}" : "false}";

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_send(req, body.c_str(), body.length());
}

static esp_err_t mqtt_config_save_handler(httpd_req_t *req) {
    if (req->content_len == 0 || req->content_len > 1024) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_request_size\"}");
    }

    String body;
    body.reserve(req->content_len + 1);
    char chunk[128];
    int remaining = req->content_len;
    while (remaining > 0) {
        const int received = httpd_req_recv(req, chunk, std::min<int>(remaining, sizeof(chunk)));
        if (received <= 0) {
            return ESP_FAIL;
        }
        body.concat(chunk, received);
        remaining -= received;
    }

    String broker = form_value(body, "broker");
    String portText = form_value(body, "port");
    String username = form_value(body, "username");
    String password = form_value(body, "password");
    broker.trim();
    username.trim();

    if (broker.length() > 63 || username.length() > 63 || password.length() > 127) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"field_too_long\"}");
    }

    char *portEnd = nullptr;
    const long parsedPort = strtol(portText.c_str(), &portEnd, 10);
    if (portText.length() == 0 || portEnd == portText.c_str() || *portEnd != '\0' ||
        parsedPort < 1 || parsedPort > 65535) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid_port\"}");
    }

    if (username.length() == 0) {
        password = "";
    } else if (password.length() == 0) {
        std::lock_guard<std::mutex> lock(g_mqtt_config_mutex);
        password = g_mqtt_config_pending.load() ? g_mqtt_pending_password : g_mqtt_password;
    }

    if (g_preferences.putString("mqtt_host", broker) == 0 ||
        g_preferences.putUShort("mqtt_port", static_cast<uint16_t>(parsedPort)) == 0 ||
        g_preferences.putString("mqtt_user", username) == 0 ||
        g_preferences.putString("mqtt_pass", password) == 0) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"storage_failed\"}");
    }

    {
        std::lock_guard<std::mutex> lock(g_mqtt_config_mutex);
        g_mqtt_pending_broker = broker;
        g_mqtt_pending_port = static_cast<uint16_t>(parsedPort);
        g_mqtt_pending_user = username;
        g_mqtt_pending_password = password;
    }
    g_mqtt_configured.store(broker.length() > 0);
    g_mqtt_config_pending.store(true);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_sendstr(req, "{\"ok\":true,\"reconnecting\":true}");
}

static String build_status_json() {
    // HTTP and WebSocket serialize independently of the UART state lock.
    // A reusable internal-RAM snapshot avoids heap churn and large task stacks.
    static std::mutex serialization_mutex;
    static StatusState state;
    std::lock_guard<std::mutex> serialization_lock(serialization_mutex);
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        state = g_state;
    }

    const uint32_t uptime = millis() / 1000;
    const uint32_t dataAge = state.lastUpdateMs == 0 ? 0 : (millis() - state.lastUpdateMs) / 1000;
    const bool live = state.readCount > 0 && dataAge < 30;
    const bool mqttConfigured = g_mqtt_configured.load();
    const bool mqttConnected = g_mqtt_connected.load();
    const bool wifiConnected = WiFi.status() == WL_CONNECTED;
    const int wifiRssi = wifiConnected ? WiFi.RSSI() : -100;
    const int wifiSignal = wifiConnected ? std::max(0, std::min(100, 2 * (wifiRssi + 100))) : 0;
    const String wifiSsid = wifiConnected ? json_escape(WiFi.SSID()) : String("");
    const String wifiIp = wifiConnected ? WiFi.localIP().toString() : String("");
    const String wifiGateway = wifiConnected ? WiFi.gatewayIP().toString() : String("");
    const String wifiMac = WiFi.macAddress();
    const String wifiApIp = g_ap_running ? WiFi.softAPIP().toString() : String("");
    const String protocol = json_escape(g_comm_protocol);
    const String serialFormat = json_escape(g_comm_serial_format);
    const String frameFormat = json_escape(g_comm_frame_format);
    const String commandFormat = json_escape(g_comm_command_format);

    String body;
    body.reserve(6144 + state.registerValueCount * 64);
    body += "{\n";
    char line[640];
    snprintf(line, sizeof(line),
        "  \"online\": true,\n"
        "  \"snifferMode\": %s,\n"
        "  \"live\": %s,\n"
        "  \"mqttConfigured\": %s,\n"
        "  \"mqttConnected\": %s,\n"
        "  \"wifiConnected\": %s,\n"
        "  \"wifiSignal\": %d,\n"
        "  \"wifiRssi\": %d,\n"
        "  \"wifiSsid\": \"%s\",\n"
        "  \"wifiIp\": \"%s\",\n"
        "  \"wifiGateway\": \"%s\",\n"
        "  \"wifiMac\": \"%s\",\n"
        "  \"wifiApActive\": %s,\n"
        "  \"wifiApIp\": \"%s\",\n"
        "  \"uptime\": %lu,\n"
        "  \"dataAge\": %lu,\n"
        "  \"readCount\": %lu,\n",
        g_sniffer_mode ? "true" : "false",
        live ? "true" : "false",
        mqttConfigured ? "true" : "false",
        mqttConnected ? "true" : "false",
        wifiConnected ? "true" : "false",
        wifiSignal,
        wifiRssi,
        wifiSsid.c_str(),
        wifiIp.c_str(),
        wifiGateway.c_str(),
        wifiMac.c_str(),
        g_ap_running ? "true" : "false",
        wifiApIp.c_str(),
        static_cast<unsigned long>(uptime),
        static_cast<unsigned long>(dataAge),
        static_cast<unsigned long>(state.readCount));
    body += line;

    auto add_float = [&](const char *name, float value) {
        if (std::isfinite(value)) {
            snprintf(line, sizeof(line), "  \"%s\": %.1f,\n", name, value);
        } else {
            snprintf(line, sizeof(line), "  \"%s\": null,\n", name);
        }
        body += line;
    };

    auto add_float2 = [&](const char *name, float value) {
        if (std::isfinite(value)) {
            snprintf(line, sizeof(line), "  \"%s\": %.2f,\n", name, value);
        } else {
            snprintf(line, sizeof(line), "  \"%s\": null,\n", name);
        }
        body += line;
    };

    add_float("aussen", state.aussen);
    add_float("vorlaufIst", state.vorlaufIst);
    add_float("vorlaufSoll", state.vorlaufSoll);
    add_float("wwIst", state.wwIst);
    add_float("wwSoll", state.wwSoll);
    add_float("pufferIst", state.pufferIst);
    add_float("pufferSoll", state.pufferSoll);
    add_float("service91", state.service91);
    add_float("service92", state.service92);
    add_float("service95", state.service95);
    add_float("service98", state.service98);
    add_float2("clockTime", state.clockTime);
    add_float2("clockDate", state.clockDate);
    add_float("clockYear", state.clockYear);
    add_float("clockMonth", state.clockMonth);
    add_float("clockDay", state.clockDay);
    add_float("clockHour", state.clockHour);
    add_float("clockMinute", state.clockMinute);

    body += "  \"clockCandidates\": [\n";
    for (size_t i = 0; i < sizeof(CLOCK_CANDIDATE_REGISTERS) / sizeof(CLOCK_CANDIDATE_REGISTERS[0]); ++i) {
        const uint16_t reg = CLOCK_CANDIDATE_REGISTERS[i];
        const RegisterValue *found = nullptr;
        for (size_t entryIndex = 0; entryIndex < state.registerValueCount; ++entryIndex) {
            const auto &entry = state.registerValues[entryIndex];
            if (entry.reg == reg) {
                found = &entry;
                break;
            }
        }
        if (found && found->seen && std::isfinite(found->value)) {
            snprintf(line, sizeof(line), "    {\"reg\":\"0x%04X\",\"value\":%.3f,\"status\":%u}", reg, found->value, found->status);
        } else {
            snprintf(line, sizeof(line), "    {\"reg\":\"0x%04X\",\"value\":null,\"status\":%u}", reg, found ? found->status : 0);
        }
        body += line;
        body += (i + 1 < sizeof(CLOCK_CANDIDATE_REGISTERS) / sizeof(CLOCK_CANDIDATE_REGISTERS[0])) ? ",\n" : "\n";
    }
    body += "  ],\n";

    snprintf(line, sizeof(line),
        "  \"modus\": \"%s\",\n"
        "  \"leistung\": %.0f,\n"
        "  \"bh1Stunden\": %.0f,\n"
        "  \"bh2Stunden\": %.0f,\n"
        "  \"stufe3Stunden\": %.0f,\n"
        "  \"wwElektrischStunden\": %.0f,\n"
        "  \"bh1Einschaltungen\": %.0f,\n"
        "  \"bh2Einschaltungen\": %.0f,\n"
        "  \"stufe3Einschaltungen\": %.0f,\n"
        "  \"wwElektrischEinschaltungen\": %.0f,\n"
        "  \"applikation\": %.0f,\n",
        state.modus,
        state.leistung,
        state.bh1Stunden,
        state.bh2Stunden,
        state.stufe3Stunden,
        state.wwElektrischStunden,
        state.bh1Einschaltungen,
        state.bh2Einschaltungen,
        state.stufe3Einschaltungen,
        state.wwElektrischEinschaltungen,
        state.applikation);
    body += line;

    snprintf(line, sizeof(line),
        "  \"fehler90\": %.0f,\n"
        "  \"fehler91\": %.0f,\n"
        "  \"fehler92\": %.0f,\n"
        "  \"fehler93\": %.0f,\n"
        "  \"fehler94\": %.0f,\n"
        "  \"fehler95\": %.0f,\n"
        "  \"fehler\": \"%s\",\n"
        "  \"fwVersion\": \"%s\",\n"
        "  \"source\": \"elesta-uart\",\n"
        "  \"protocol\": \"%s\",\n"
        "  \"serialFormat\": \"%s\",\n"
        "  \"frameFormat\": \"%s\",\n"
        "  \"commandFormat\": \"%s\",\n"
        "  \"params\": {\n",
        state.fehler90,
        state.fehler91,
        state.fehler92,
        state.fehler93,
        state.fehler94,
        state.fehler95,
        state.fehler,
        FW_VERSION,
        protocol.c_str(),
        serialFormat.c_str(),
        frameFormat.c_str(),
        commandFormat.c_str());
    body += line;

    for (size_t i = 0; i < state.registerValueCount; ++i) {
        const auto &entry = state.registerValues[i];
        snprintf(line, sizeof(line), "    \"0x%04X\": ", entry.reg);
        body += line;
        const bool confidential = entry.reg == REG_SERVICE_90 ||
                                  entry.reg == REG_SERVICE_96 ||
                                  entry.reg == REG_SERVICE_97;
        if (confidential) {
            body += "null";
        } else if (entry.seen && std::isfinite(entry.value)) {
            snprintf(line, sizeof(line), "%.3f", entry.value);
            body += line;
        } else {
            body += "null";
        }
        body += (i + 1 < state.registerValueCount) ? ",\n" : "\n";
    }
    body += "  },\n  \"paramSeen\": {\n";
    for (size_t i = 0; i < state.registerValueCount; ++i) {
        const auto &entry = state.registerValues[i];
        snprintf(line, sizeof(line), "    \"0x%04X\": %s", entry.reg, entry.seen ? "true" : "false");
        body += line;
        body += (i + 1 < state.registerValueCount) ? ",\n" : "\n";
    }
    body += "  },\n";
    snprintf(line, sizeof(line),
        "  \"memory\": {\"internalFree\":%u,\"internalMinFree\":%u,"
        "\"internalLargestBlock\":%u,\"psramTotal\":%u,\"psramFree\":%u,"
        "\"webCacheBytes\":%u,\"cpuMHz\":%u}\n}\n",
        static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        static_cast<unsigned>(ESP.getPsramSize()),
        static_cast<unsigned>(ESP.getFreePsram()),
        static_cast<unsigned>(g_web_cache_bytes),
        static_cast<unsigned>(getCpuFrequencyMhz()));
    body += line;

    return body;
}

static void mqtt_append_float(String &payload, const char *name, float value, unsigned int precision = 1) {
    if (payload.length() > 1) {
        payload += ',';
    }
    payload += '"';
    payload += name;
    payload += "\":";
    payload += std::isfinite(value) ? String(value, precision) : String("null");
}

struct MqttSample {
    bool initialized = false;
    uint32_t sampled_ms = 0;
    float value = NAN;
};

static float mqtt_sample_value(MqttSample &sample, float value, uint32_t now_ms, uint32_t interval_ms = 60000) {
    if (!sample.initialized ||
        std::isfinite(value) != std::isfinite(sample.value) ||
        now_ms - sample.sampled_ms >= interval_ms) {
        sample.initialized = true;
        sample.sampled_ms = now_ms;
        sample.value = value;
    }
    return sample.value;
}
static String build_mqtt_state_json() {
    const bool wifiConnected = WiFi.status() == WL_CONNECTED;
    const int wifiRssi = wifiConnected ? WiFi.RSSI() : -100;
    std::lock_guard<std::mutex> lock(g_state_mutex);

    String payload;
    payload.reserve(600);
    payload = "{";
    // Keep slow telemetry independent of the live control and fault values.
    const uint32_t sample_now_ms = millis();
    static MqttSample outdoor_sample, hot_water_sample, buffer_sample, wifi_sample, flow_sample;
    mqtt_append_float(payload, "aussen", mqtt_sample_value(outdoor_sample, g_state.aussen, sample_now_ms));
    mqtt_append_float(payload, "vorlaufIst", mqtt_sample_value(flow_sample, g_state.vorlaufIst, sample_now_ms, 30000));
    mqtt_append_float(payload, "vorlaufSoll", g_state.vorlaufSoll);
    mqtt_append_float(payload, "wwIst", mqtt_sample_value(hot_water_sample, g_state.wwIst, sample_now_ms));
    mqtt_append_float(payload, "wwSoll", g_state.wwSoll);
    mqtt_append_float(payload, "pufferIst", mqtt_sample_value(buffer_sample, g_state.pufferIst, sample_now_ms));
    mqtt_append_float(payload, "pufferSoll", g_state.pufferSoll);
    mqtt_append_float(payload, "leistung", g_state.leistung);
    mqtt_append_float(payload, "fehler90", g_state.fehler90, 0);
    mqtt_append_float(payload, "fehler91", g_state.fehler91, 0);
    mqtt_append_float(payload, "fehler92", g_state.fehler92, 0);
    mqtt_append_float(payload, "fehler93", g_state.fehler93, 0);
    mqtt_append_float(payload, "fehler94", g_state.fehler94, 0);
    mqtt_append_float(payload, "fehler95", g_state.fehler95, 0);
    mqtt_append_float(payload, "bh1Stunden", g_state.bh1Stunden, 0);
    mqtt_append_float(payload, "bh2Stunden", g_state.bh2Stunden, 0);
    mqtt_append_float(payload, "dataAge", g_state.lastUpdateMs == 0 ? NAN : (millis() - g_state.lastUpdateMs) / 1000.0f, 0);
    // Publish diagnostic counters at most once per minute.
    static bool diagnostics_initialized = false;
    static uint32_t diagnostics_ms = 0;
    static uint32_t diagnostics_read_count = 0;
    static float diagnostics_uptime = 0.0f;
    const uint32_t now_ms = millis();
    if (!diagnostics_initialized || now_ms - diagnostics_ms >= 60000) {
        diagnostics_initialized = true;
        diagnostics_ms = now_ms;
        diagnostics_read_count = g_state.readCount;
        diagnostics_uptime = now_ms / 1000.0f;
    }
    mqtt_append_float(payload, "readCount", static_cast<float>(diagnostics_read_count), 0);
    mqtt_append_float(payload, "uptime", diagnostics_uptime, 0);
    mqtt_append_float(payload, "wifiRssi", mqtt_sample_value(wifi_sample, wifiRssi, sample_now_ms), 0);
    payload += '}';
    return payload;
}

static bool mqtt_publish_discovery(const MqttEntity &entity) {
    char topic[160];
    snprintf(topic, sizeof(topic), "homeassistant/sensor/%s/%s/config", MQTT_DEVICE_ID, entity.id);

    String payload;
    payload.reserve(640);
    payload = "{\"name\":\"";
    payload += entity.name;
    payload += "\",\"unique_id\":\"";
    payload += MQTT_DEVICE_ID;
    payload += '_';
    payload += entity.id;
    payload += "\",\"state_topic\":\"";
    payload += MQTT_STATE_TOPIC;
    payload += "\",\"value_template\":\"{{ value_json.";
    payload += entity.field;
    payload += " }}\",\"availability_topic\":\"";
    payload += MQTT_AVAILABILITY_TOPIC;
    payload += "\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\"";
    if (entity.unit[0] != '\0') {
        payload += ",\"unit_of_measurement\":\"";
        payload += entity.unit;
        payload += '"';
    }
    if (entity.device_class[0] != '\0') {
        payload += ",\"device_class\":\"";
        payload += entity.device_class;
        payload += '"';
    }
    if (entity.state_class[0] != '\0') {
        payload += ",\"state_class\":\"";
        payload += entity.state_class;
        payload += '"';
    }
    if (entity.category[0] != '\0') {
        payload += ",\"entity_category\":\"";
        payload += entity.category;
        payload += '"';
    }
    payload += ",\"device\":{\"identifiers\":[\"";
    payload += MQTT_DEVICE_ID;
    payload += "\"],\"name\":\"Elesta RDO374\",\"manufacturer\":\"Elesta\",\"model\":\"RDO374 / ESP32\",\"sw_version\":\"";
    payload += FW_VERSION;
    payload += "\"}}";

    return g_mqtt_client.publish(topic, payload.c_str(), true);
}

static void mqtt_publish_discovery() {
    for (const auto &entity : MQTT_ENTITIES) {
        if (!mqtt_publish_discovery(entity)) {
            ESP_LOGW(TAG, "MQTT discovery publish failed for %s", entity.id);
        }
    }
}

static bool mqtt_publish_state() {
    const String payload = build_mqtt_state_json();
    if (!g_mqtt_client.publish(MQTT_STATE_TOPIC, payload.c_str(), true)) {
        ESP_LOGW(TAG, "MQTT state publish failed");
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_mqtt_last_read_count = g_state.readCount;
    }
    g_mqtt_last_publish_ms = millis();
    return true;
}

static void mqtt_start() {
    {
        std::lock_guard<std::mutex> lock(g_mqtt_config_mutex);
        g_mqtt_broker = g_preferences.getString("mqtt_host", MQTT_BROKER);
        g_mqtt_port = g_preferences.getUShort("mqtt_port", 1883);
        g_mqtt_user = g_preferences.getString("mqtt_user", MQTT_USER);
        g_mqtt_password = g_preferences.getString("mqtt_pass", MQTT_PASSWORD);
    }
    g_mqtt_configured.store(g_mqtt_broker.length() > 0);
    if (!g_mqtt_configured.load()) {
        ESP_LOGW(TAG, "MQTT not configured; Home Assistant discovery disabled");
        return;
    }
    g_mqtt_client.setServer(g_mqtt_broker.c_str(), g_mqtt_port);
    g_mqtt_client.setBufferSize(1024);
    ESP_LOGI(TAG, "Home Assistant MQTT configured");
}

static void mqtt_loop() {
    if (g_mqtt_config_pending.exchange(false)) {
        if (g_mqtt_client.connected()) {
            g_mqtt_client.disconnect();
        }
        g_mqtt_connected.store(false);
        {
            std::lock_guard<std::mutex> lock(g_mqtt_config_mutex);
            g_mqtt_broker = g_mqtt_pending_broker;
            g_mqtt_port = g_mqtt_pending_port;
            g_mqtt_user = g_mqtt_pending_user;
            g_mqtt_password = g_mqtt_pending_password;
        }
        g_mqtt_client.setServer(g_mqtt_broker.c_str(), g_mqtt_port);
        g_mqtt_last_attempt_ms = 0;
    }

    if (!g_mqtt_configured.load()) {
        if (g_mqtt_client.connected()) {
            g_mqtt_client.disconnect();
        }
        g_mqtt_connected.store(false);
        return;
    }

    if (WiFi.status() != WL_CONNECTED) {
        if (g_mqtt_client.connected()) {
            g_mqtt_client.disconnect();
        }
        g_mqtt_connected.store(false);
        return;
    }

    const uint32_t now = millis();
    if (!g_mqtt_client.connected()) {
        g_mqtt_connected.store(false);
        if (now - g_mqtt_last_attempt_ms < MQTT_RECONNECT_INTERVAL_MS) {
            return;
        }
        g_mqtt_last_attempt_ms = now;

        String clientId = String("esp32-elesta-") + WiFi.macAddress();
        clientId.replace(":", "");
        const bool connected = g_mqtt_user.length() > 0
            ? g_mqtt_client.connect(clientId.c_str(), g_mqtt_user.c_str(), g_mqtt_password.c_str(),
                                    MQTT_AVAILABILITY_TOPIC, 0, true, "offline")
            : g_mqtt_client.connect(clientId.c_str(), MQTT_AVAILABILITY_TOPIC, 0, true, "offline");
        if (!connected) {
            ESP_LOGD(TAG, "MQTT connect failed, state=%d", g_mqtt_client.state());
            return;
        }

        g_mqtt_connected.store(true);
        g_mqtt_client.publish(MQTT_AVAILABILITY_TOPIC, "online", true);
        ESP_LOGI(TAG, "Home Assistant MQTT connected");
        mqtt_publish_discovery();
        mqtt_publish_state();
        return;
    }

    g_mqtt_connected.store(true);
    g_mqtt_client.loop();

    uint32_t readCount = 0;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        readCount = g_state.readCount;
    }
    if (now - g_mqtt_last_publish_ms >= MQTT_STATE_INTERVAL_MS &&
        (readCount != g_mqtt_last_read_count || now - g_mqtt_last_publish_ms >= 15000)) {
        mqtt_publish_state();
    }
}

static esp_err_t status_handler(httpd_req_t *req) {
    const String body = build_status_json();
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, body.c_str(), body.length());
}

static const char *html = R"HTML(
<!doctype html>
<html lang="de">
  <head>
    <meta charset="UTF-8" />
    <meta name="viewport" content="width=device-width,initial-scale=1" />
    <title>Heizung</title>
    <style>
      body {
        margin: 0;
        font-family: Arial, sans-serif;
        background: #09111b;
        color: #edf7ff;
      }
      .shell {
        max-width: 960px;
        margin: 32px auto;
        padding: 24px;
        background: #101b2b;
        border: 1px solid rgba(146, 169, 195, 0.25);
        border-radius: 18px;
      }
      .grid {
        display: grid;
        grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
        gap: 16px;
      }
      .card {
        background: #162536;
        border: 1px solid rgba(146, 169, 195, 0.2);
        border-radius: 12px;
        padding: 18px;
      }
      .label { color: #9bb0c8; font-size: 12px; text-transform: uppercase; }
      .value { font-size: 2rem; font-weight: bold; margin-top: 8px; }
      .status { margin-top: 24px; font-size: 1.1rem; }
    </style>
  </head>
  <body>
    <div class="shell">
      <h1>ESP32-Elesta-Web</h1>
      <div class="status" id="status">Lade Daten...</div>
      <div class="grid" style="margin-top: 24px;">
        <div class="card"><div class="label">Außen</div><div class="value" id="aussen">--</div></div>
        <div class="card"><div class="label">Vorlauf Ist</div><div class="value" id="vorlaufIst">--</div></div>
        <div class="card"><div class="label">Vorlauf Soll</div><div class="value" id="vorlaufSoll">--</div></div>
        <div class="card"><div class="label">WW Ist</div><div class="value" id="wwIst">--</div></div>
        <div class="card"><div class="label">WW Soll</div><div class="value" id="wwSoll">--</div></div>
        <div class="card"><div class="label">Puffer Soll</div><div class="value" id="pufferSoll">--</div></div>
      </div>
    </div>

    <script>
      async function load() {
        const res = await fetch('/api/status');
        const data = await res.json();
        document.getElementById('status').textContent = 'Modus: ' + data.modus + ' | Leistung: ' + data.leistung + '% | Fehler: ' + data.fehler;
        document.getElementById('aussen').textContent = data.aussen + ' °C';
        document.getElementById('vorlaufIst').textContent = data.vorlaufIst + ' °C';
        document.getElementById('vorlaufSoll').textContent = data.vorlaufSoll + ' °C';
        document.getElementById('wwIst').textContent = data.wwIst + ' °C';
        document.getElementById('wwSoll').textContent = data.wwSoll + ' °C';
        document.getElementById('pufferSoll').textContent = data.pufferSoll + ' °C';
      }
      load();
      setInterval(load, 5000);
    </script>
  </body>
</html>
)HTML";

static const char *dashboard_html = R"HTML(
<!doctype html>
<html lang="de">
  <head>
    <meta charset="UTF-8" />
    <meta name="viewport" content="width=device-width,initial-scale=1" />
    <title>Waermepumpe</title>
    <style>
:root{--bg:#101418;--panel:#1a2027;--line:#394653;--text:#f3f7fa;--muted:#aab6c2;--heat:#ffb35c;--water:#6ec6ff;--ok:#67d483;--fault:#ff6b6b}
*{box-sizing:border-box}
body{margin:0;font-family:Segoe UI,Arial,sans-serif;background:var(--bg);color:var(--text)}
.shell{width:min(1180px,calc(100vw - 24px));margin:18px auto 28px}
header{display:flex;justify-content:space-between;gap:16px;align-items:flex-start;padding:18px 0}
h1,h2{margin:0;letter-spacing:0}h1{font-size:2rem}h2{font-size:1rem}
.sub,.text-link{color:var(--muted);margin-top:6px}.text-link{display:inline-block;color:var(--water);text-decoration:none}
.head-actions{display:flex;gap:10px;align-items:center;flex-wrap:wrap;justify-content:flex-end}
button.refresh{border:1px solid var(--line);border-radius:8px;background:#24303a;color:var(--text);padding:8px 12px;font:inherit;font-weight:700;cursor:pointer}.live-status{display:inline-flex;align-items:center;border:1px solid #8d3131;border-radius:8px;background:#341717;color:#ffecec;padding:8px 12px;font-weight:800}.live-status.live{border-color:#3d7b4a;background:#17341f;color:#eaffef}.live-status.reading{animation:livePulse .75s ease-in-out 1;border-color:#67d483}@keyframes livePulse{0%,100%{box-shadow:0 0 0 0 rgba(103,212,131,.38);filter:brightness(1)}50%{box-shadow:0 0 0 8px rgba(103,212,131,0);filter:brightness(1.25)}}
button.refresh:disabled{opacity:.6;cursor:wait}
.pill{border:1px solid var(--line);border-radius:999px;padding:8px 12px;color:var(--muted);background:#151b21;font-weight:700}
.pill.live{color:#eaffef;border-color:#3d7b4a;background:#17341f}.pill.warn{color:#fff2cc;border-color:#8d7131;background:#382d18}
.card{background:var(--panel);border:1px solid var(--line);border-radius:8px;padding:16px;min-width:0}
.card.fault{border-color:#874040;background:#241d20}.card.ok{border-color:#386744}
.hero{display:grid;grid-template-columns:1fr auto;gap:16px;align-items:center;border-left:4px solid var(--heat);margin-bottom:14px}
.label{color:var(--muted);font-size:.82rem}.mode{font-size:1.45rem;font-weight:800;margin-top:4px}
.bar{height:10px;border-radius:999px;background:#303944;overflow:hidden;margin-top:12px}.bar span{display:block;height:100%;width:0%;background:linear-gradient(90deg,var(--water),var(--heat))}
.hero-stats{display:flex;gap:18px;flex-wrap:wrap;margin-top:14px}.hero-stats span{display:block;color:var(--muted);font-size:.78rem}.hero-stats strong{font-size:.95rem}
.power{width:128px;height:128px;border-radius:50%;display:grid;place-items:center;background:conic-gradient(var(--heat) 0deg,#303944 0deg)}
.power div{width:88px;height:88px;border-radius:50%;display:grid;place-items:center;background:var(--panel);font-size:1.35rem;font-weight:800;border:1px solid var(--line)}
.tabs{display:flex;gap:8px;flex-wrap:wrap;margin:0 0 14px}.tab{border:1px solid var(--line);border-radius:8px;background:#151b21;color:var(--muted);padding:9px 12px;font:inherit;font-weight:700;cursor:pointer;text-decoration:none}.tab.active{background:#24303a;color:var(--text);border-color:#526270}
.tab-panel{display:none}.tab-panel.active{display:block}.layout.tab-panel.active{display:grid}
.layout{display:grid;grid-template-columns:1.2fr .8fr;gap:14px}.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px}.stack{display:grid;gap:14px;align-content:start}
.grid.four{grid-template-columns:repeat(4,minmax(0,1fr))}
.section-title,.panel-head{display:flex;justify-content:space-between;gap:12px;align-items:center;margin:2px 0 10px}.section-title span,.panel-head span{color:var(--muted);font-size:.82rem}
.panel-head span.ok{color:var(--ok)}.panel-head span.fault{color:var(--fault)}
.metric{min-height:132px}.value{font-size:2.35rem;font-weight:800;margin-top:10px;letter-spacing:0}.unit{color:var(--muted);font-size:1rem;font-weight:600}.delta{margin-top:8px;color:var(--muted)}
.table{display:grid}.row{display:flex;justify-content:space-between;gap:12px;padding:11px 0;border-bottom:1px solid var(--line)}.row:last-child{border-bottom:0}.row span{color:var(--muted)}.row strong{text-align:right}
@media(max-width:820px){.layout,.grid,.grid.four{grid-template-columns:1fr}header{flex-direction:column}.head-actions{justify-content:flex-start}.hero{grid-template-columns:1fr}.power{width:112px;height:112px}.power div{width:78px;height:78px}}

    </style>
  </head>
  <body>
    <div class="shell">
      <header>
        <div>
          <h1>Waermepumpe</h1>
          <div class="sub">Elesta RDO374 Live-Daten</div>
          <a class="text-link" href="/wifi">WLAN einrichten</a>
        </div>
        <div class="head-actions">
          <div class="live-status warn" id="liveStatus"><span id="statusPill">Live</span></div>
        </div>
      </header>

      <section class="hero card">
        <div>
          <div class="label">Aktueller Betrieb</div>
          <div class="mode" id="modus">--</div>
          <div class="bar"><span id="leistungBar"></span></div>
          <div class="hero-stats">
            <div><span>Daten-Wartezeit</span><strong id="dataAgeHero">--</strong></div>
            <div><span>Antworten</span><strong id="readCountHero">--</strong></div>
          </div>
        </div>
        <div class="power" id="powerRing"><div id="leistung">--%</div></div>
      </section>

      <nav class="tabs" aria-label="Ansichten">
        <a class="tab" href="/" data-tab-link="overview">Uebersicht</a>
        <a class="tab" href="/temperaturen" data-tab-link="temps">Temperaturen</a>
        <a class="tab" href="/zaehler" data-tab-link="counters">Zaehler</a>
        <a class="tab" href="/kommunikation" data-tab-link="comms">Kommunikation</a>
      </nav>

      <main class="layout tab-panel" data-panel="overview">
        <section>
          <div class="section-title">
            <h2>Temperaturen</h2>
          </div>
          <div class="grid">
            <article class="card metric"><div class="label">Aussen</div><div class="value"><span id="aussen">--.-</span> <span class="unit">&deg;C</span></div></article>
            <article class="card metric"><div class="label">Vorlauf</div><div class="value"><span id="vorlaufIst">--.-</span> <span class="unit">&deg;C</span></div><div class="delta" id="vorlaufDelta">Soll --.- C</div></article>
            <article class="card metric"><div class="label">Warmwasser</div><div class="value"><span id="wwIst">--.-</span> <span class="unit">&deg;C</span></div><div class="delta" id="wwDelta">Soll --.- C</div></article>
            <article class="card metric"><div class="label">Puffer</div><div class="value"><span id="pufferIst">--.-</span> <span class="unit">&deg;C</span></div><div class="delta" id="pufferDelta">Soll --.- C</div></article>
          </div>
        </section>

        <aside class="stack">
          <section class="card status-card" id="faultCard">
            <div class="panel-head"><h2>System</h2><span id="systemState">--</span></div>
            <div class="table">
              <div class="row"><span>Fehler</span><strong id="fehler">--</strong></div>
              <div class="row"><span>Fehler 90-95</span><strong id="fehlerRegs">--</strong></div>
              <div class="row"><span>Applikation</span><strong id="applikation">--</strong></div>
            </div>
          </section>

          <section class="card">
            <div class="panel-head"><h2>Zaehler</h2></div>
            <div class="table">
              <div class="row"><span>BH1/BH2 Stunden</span><strong id="bhHours">--</strong></div>
              <div class="row"><span>Stufe3/WW el. Stunden</span><strong id="extraHours">--</strong></div>
              <div class="row"><span>BH1/BH2 Starts</span><strong id="bhStarts">--</strong></div>
              <div class="row"><span>Stufe3/WW el. Starts</span><strong id="extraStarts">--</strong></div>
            </div>
          </section>

          <section class="card">
            <div class="panel-head"><h2>Kommunikation</h2><span id="source">--</span></div>
            <div class="table">
              <div class="row"><span>Uptime</span><strong id="uptime">--</strong></div>
            </div>
          </section>
        </aside>
      </main>

      <main class="tab-panel" data-panel="temps">
        <div class="section-title"><h2>Temperaturen</h2></div>
        <div class="grid four">
          <article class="card metric"><div class="label">Aussen</div><div class="value"><span id="aussenDetail">--.-</span> <span class="unit">&deg;C</span></div></article>
          <article class="card metric"><div class="label">Vorlauf Ist</div><div class="value"><span id="vorlaufIstDetail">--.-</span> <span class="unit">&deg;C</span></div><div class="delta" id="vorlaufDeltaDetail">Soll --.- C</div></article>
          <article class="card metric"><div class="label">Warmwasser Ist</div><div class="value"><span id="wwIstDetail">--.-</span> <span class="unit">&deg;C</span></div><div class="delta" id="wwDeltaDetail">Soll --.- C</div></article>
          <article class="card metric"><div class="label">Puffer Ist</div><div class="value"><span id="pufferIstDetail">--.-</span> <span class="unit">&deg;C</span></div><div class="delta" id="pufferDeltaDetail">Soll --.- C</div></article>
        </div>
      </main>

      <main class="tab-panel" data-panel="counters">
        <section class="card">
          <div class="panel-head"><h2>Zaehler</h2></div>
          <div class="table">
            <div class="row"><span>BH1/BH2 Stunden</span><strong id="bhHoursDetail">--</strong></div>
            <div class="row"><span>Stufe3/WW el. Stunden</span><strong id="extraHoursDetail">--</strong></div>
            <div class="row"><span>BH1/BH2 Starts</span><strong id="bhStartsDetail">--</strong></div>
            <div class="row"><span>Stufe3/WW el. Starts</span><strong id="extraStartsDetail">--</strong></div>
          </div>
        </section>
      </main>

      <main class="tab-panel" data-panel="comms">
        <section class="card">
          <div class="panel-head"><h2>Kommunikation</h2><span id="sourceDetail">--</span></div>
          <div class="table">
            <div class="row"><span>Status</span><strong id="liveDetail">--</strong></div>
            <div class="row"><span>Registerantworten</span><strong id="readCountDetail">--</strong></div>
            <div class="row"><span>Daten-Wartezeit</span><strong id="dataAgeDetail">--</strong></div>
            <div class="row"><span>Uptime</span><strong id="uptimeDetail">--</strong></div>
            <div class="row"><span>Protokoll</span><strong id="protocolDetail">--</strong></div>
            <div class="row"><span>Seriell</span><strong id="serialFormatDetail">--</strong></div>
            <div class="row"><span>Frame</span><strong id="frameFormatDetail">--</strong></div>
            <div class="row"><span>Kommandos</span><strong id="commandFormatDetail">--</strong></div>
          </div>
                    <form id="communicationConfigForm" style="margin-top:16px;display:grid;gap:10px;">
                        <label for="baudRateInput" style="display:grid;gap:6px;color:#aab6c2;font-size:.85rem;">Baudrate
                            <select id="baudRateInput" name="baudRate" style="padding:10px;border:1px solid #394653;border-radius:6px;background:#101418;color:#f3f7fa;">
                                <option value="600">600</option><option value="1200">1200</option><option value="2400">2400</option><option value="4800">4800</option><option value="9600">9600</option><option value="19200">19200</option>
                            </select>
                        </label>
                        <button type="submit" style="padding:10px 14px;border-radius:6px;border:1px solid #394653;background:#24303a;color:#f3f7fa;font-weight:700;cursor:pointer;">Speichern</button>
                        <span id="communicationConfigMessage" role="status" aria-live="polite"></span>
          </form>
        </section>
      </main>
    </div>
    <script>
'use strict';
const set=(id,v)=>{const e=document.getElementById(id);if(e)e.textContent=v};
const fmt=v=>v!==null&&v!==undefined&&Number.isFinite(Number(v))?Number(v).toFixed(1):'--.-';
const dur=v=>{v=Math.max(0,Number(v)||0);const h=Math.floor(v/3600),m=Math.floor(v%3600/60),s=Math.floor(v%60);return h?`${h}h ${m}m`:m?`${m}m ${s}s`:`${s}s`};
function fillCommunicationForm(data){
  const protocol=data.protocol||'RDO-com';
  const serialFormat=data.serialFormat||'9600 8N1';
  const frameFormat=data.frameFormat||'Header-XOR + CRC-16/XMODEM';
  const commandFormat=data.commandFormat||'Data Points + Domain 0x000A';
  set('protocolDetail',protocol);set('serialFormatDetail',serialFormat);set('frameFormatDetail',frameFormat);set('commandFormatDetail',commandFormat);
    const baudRateInput=document.getElementById('baudRateInput');
    const baudRate=(serialFormat.match(/^\s*(\d+)/)||[])[1]||'9600';
    if(baudRateInput&&document.activeElement!==baudRateInput)baudRateInput.value=baudRate;
}
function render(data){
  fillCommunicationForm(data);
  set('aussen',fmt(data.aussen));set('vorlaufIst',fmt(data.vorlaufIst));set('wwIst',fmt(data.wwIst));set('pufferIst',fmt(data.pufferIst));
  set('aussenDetail',fmt(data.aussen));set('vorlaufIstDetail',fmt(data.vorlaufIst));set('wwIstDetail',fmt(data.wwIst));set('pufferIstDetail',fmt(data.pufferIst));
  set('vorlaufDelta',`Soll ${fmt(data.vorlaufSoll)} C`);set('wwDelta',`Soll ${fmt(data.wwSoll)} C`);set('pufferDelta',`Soll ${fmt(data.pufferSoll)} C`);
  set('vorlaufDeltaDetail',`Soll ${fmt(data.vorlaufSoll)} C`);set('wwDeltaDetail',`Soll ${fmt(data.wwSoll)} C`);set('pufferDeltaDetail',`Soll ${fmt(data.pufferSoll)} C`);
  set('modus',data.modus||'Unbekannt');set('fehler',data.fehler||'Keine');
  const errorRegs=[data.fehler90,data.fehler91,data.fehler92,data.fehler93,data.fehler94,data.fehler95].map(v=>Math.round(Number(v)||0));
  const hasFault=(data.fehler&&data.fehler!=='Keine')||errorRegs.some(v=>v!==0);
  set('fehlerRegs',errorRegs.join('/'));set('systemState',hasFault?'Stoerung':'OK');
  const bhHours=`${Math.round(Number(data.bh1Stunden)||0)} / ${Math.round(Number(data.bh2Stunden)||0)} h`;set('bhHours',bhHours);set('bhHoursDetail',bhHours);
  const extraHours=`${Math.round(Number(data.stufe3Stunden)||0)} / ${Math.round(Number(data.wwElektrischStunden)||0)} h`;set('extraHours',extraHours);set('extraHoursDetail',extraHours);
  const bhStarts=`${Math.round(Number(data.bh1Einschaltungen)||0)} / ${Math.round(Number(data.bh2Einschaltungen)||0)}`;set('bhStarts',bhStarts);set('bhStartsDetail',bhStarts);
  const extraStarts=`${Math.round(Number(data.stufe3Einschaltungen)||0)} / ${Math.round(Number(data.wwElektrischEinschaltungen)||0)}`;set('extraStarts',extraStarts);set('extraStartsDetail',extraStarts);
  set('applikation',Math.round(Number(data.applikation)||0));set('source',data.source||'--');set('sourceDetail',data.source||'--');set('readCount',data.readCount??'--');set('readCountHero',data.readCount??'--');set('readCountDetail',data.readCount??'--');
    const age=data.readCount?dur(data.dataAge):'noch keine Daten';set('dataAge',age);set('dataAgeHero',age);set('dataAgeDetail',age);set('uptime',dur(data.uptime));set('uptimeDetail',dur(data.uptime));
  const p=Math.max(0,Math.min(100,Number(data.leistung)||0));set('leistung',`${Math.round(p)}%`);set('leistungText',`${Math.round(p)}%`);
  document.getElementById('leistungBar').style.width=`${p}%`;
  document.getElementById('powerRing').style.background=`conic-gradient(var(--heat) 0deg ${p*3.6}deg,#303944 ${p*3.6}deg)`;
  const liveStatus=document.getElementById('liveStatus');const pill=document.getElementById('statusPill');if(pill)pill.textContent='Live';if(liveStatus){liveStatus.classList.toggle('live',!!data.live);liveStatus.classList.toggle('warn',!data.live);liveStatus.classList.remove('reading');void liveStatus.offsetWidth;liveStatus.classList.add('reading');}
  set('liveDetail',data.live?'live':'wartet');
  const faultCard=document.getElementById('faultCard');if(faultCard)faultCard.className=`card status-card ${hasFault?'fault':'ok'}`;
  const systemState=document.getElementById('systemState');if(systemState)systemState.className=hasFault?'fault':'ok';
}
const routeMap={'/':'overview','/temperaturen':'temps','/zaehler':'counters','/kommunikation':'comms'};
function applyRoute(){
  const route=routeMap[window.location.pathname]||'overview';
  document.querySelectorAll('[data-tab-link]').forEach(tab=>tab.classList.toggle('active',tab.dataset.tabLink===route));
  document.querySelectorAll('.tab-panel').forEach(panel=>panel.classList.toggle('active',panel.dataset.panel===route));
}
applyRoute();
async function load(){
  try{const res=await fetch('/api/status',{cache:'no-store'});render(await res.json())}
  catch(e){const liveStatus=document.getElementById('liveStatus');if(liveStatus){liveStatus.classList.remove('live');liveStatus.classList.add('warn')}const label=document.getElementById('statusPill');if(label)label.textContent='Live'}
}
async function saveCommunicationConfig(event){
  event.preventDefault();
  const form=document.getElementById('communicationConfigForm');
  if(!form)return;
  const formData=new FormData(form);
  const payload=new URLSearchParams(formData);
    const message=document.getElementById('communicationConfigMessage');
    if(message)message.textContent='Speichere...';
  try{
    const res=await fetch('/api/communication-config/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:payload.toString()});
        const result=await res.json();
        if(!res.ok||!result.ok){throw new Error('save failed');}
    await load();
        if(message)message.textContent='Baudrate gespeichert.';
  }catch(e){
        if(message)message.textContent='Speichern fehlgeschlagen.';
  }
}
const communicationForm=document.getElementById('communicationConfigForm');if(communicationForm)communicationForm.addEventListener('submit',saveCommunicationConfig);
load();setInterval(load,3000);

    </script>
  </body>
</html>
)HTML";

static esp_err_t send_web_asset(httpd_req_t *req, size_t index, const char *mime) {
    const auto &asset = g_web_assets[index];
    httpd_resp_set_type(req, mime);
    // Revalidate on each page load; a filesystem-only OTA must not leave stale JS.
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    if (asset.data) {
        constexpr size_t chunk_size = 8192;
        for (size_t offset = 0; offset < asset.size; offset += chunk_size) {
            const size_t count = std::min(chunk_size, asset.size - offset);
            const esp_err_t err = httpd_resp_send_chunk(req,
                reinterpret_cast<const char *>(asset.data + offset), count);
            if (err != ESP_OK) return err;
        }
        return httpd_resp_send_chunk(req, nullptr, 0);
    }
    File file = LittleFS.open(asset.path, "r");
    if (!file) {
        if (index == 0) return httpd_resp_send(req, dashboard_html, HTTPD_RESP_USE_STRLEN);
        httpd_resp_set_status(req, "404 Not Found");
        return httpd_resp_sendstr(req, "Web asset missing");
    }
    char chunk[2048];
    while (file.available()) {
        const size_t count = file.readBytes(chunk, sizeof(chunk));
        if (count == 0) return ESP_FAIL;
        const esp_err_t err = httpd_resp_send_chunk(req, chunk, count);
        if (err != ESP_OK) return err;
    }
    return httpd_resp_send_chunk(req, nullptr, 0);
}

static esp_err_t root_handler(httpd_req_t *req) {
    char host[64] = {};
    if (WiFi.status() != WL_CONNECTED &&
        httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) == ESP_OK &&
        (strcmp(host, "192.168.4.1") == 0 || strncmp(host, "192.168.4.1:", 12) == 0)) {
        return wifi_config_handler(req);
    }
    return send_web_asset(req, 0, "text/html");
}

static esp_err_t css_handler(httpd_req_t *req) {
    return send_web_asset(req, 1, "text/css");
}

static esp_err_t js_handler(httpd_req_t *req) {
    return send_web_asset(req, 2, "application/javascript");
}

static esp_err_t backup_js_handler(httpd_req_t *req) {
    return send_web_asset(req, 3, "application/javascript");
}

static esp_err_t wifi_config_handler(httpd_req_t *req) {
    const String saved_ssid = g_preferences.getString("ssid", WIFI_SSID);
    const String saved_pass = g_preferences.getString("pass", WIFI_PASSWORD);
    const String ip = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("-");
    String networks;

    const int count = WiFi.scanNetworks(false, true);
    if (count <= 0) {
        networks = "<p class=\"muted\">Keine WLANs gefunden. Seite neu laden, um erneut zu scannen.</p>";
    } else {
        networks = "<div class=\"networks\">";
        for (int i = 0; i < count; ++i) {
            const String ssid = html_escape(WiFi.SSID(i));
            const int32_t rssi = WiFi.RSSI(i);
            const bool locked = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
            networks += "<button class=\"network\" type=\"button\" data-ssid=\"";
            networks += ssid;
            networks += "\"><span>";
            networks += ssid.length() ? ssid : String("(versteckt)");
            networks += "</span><small>";
            networks += String(rssi);
            networks += " dBm ";
            networks += locked ? "gesichert" : "offen";
            networks += "</small></button>";
        }
        networks += "</div>";
    }
    WiFi.scanDelete();

    String body;
    body.reserve(4096 + networks.length());
    body +=
        "<!doctype html><html lang=\"de\"><head><meta charset=\"UTF-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>WLAN</title><style>body{margin:0;font-family:Segoe UI,Arial,sans-serif;background:#101418;color:#f3f7fa}"
        ".shell{width:min(640px,calc(100vw - 24px));margin:28px auto}.card{background:#1a2027;border:1px solid #394653;border-radius:8px;padding:18px}"
        "label{display:block;color:#aab6c2;margin-top:14px}input{width:100%;box-sizing:border-box;margin-top:6px;padding:10px;border-radius:6px;border:1px solid #394653;background:#101418;color:#f3f7fa}"
        "button{padding:10px 14px;border-radius:8px;border:1px solid #394653;background:#24303a;color:#f3f7fa;font-weight:700;cursor:pointer}.save{margin-top:18px}"
        ".muted{color:#aab6c2}.networks{display:grid;gap:8px;margin-top:12px}.network{display:flex;justify-content:space-between;gap:12px;align-items:center;text-align:left;width:100%}"
        ".network:hover{border-color:#6ec6ff}.network small{color:#aab6c2;white-space:nowrap}a{color:#6ec6ff}</style></head>"
        "<body><main class=\"shell\"><section class=\"card\"><h1>WLAN einrichten</h1><p class=\"muted\">AP: ESP32-Elesta-Web, IP: 192.168.4.1<br>Aktuelle LAN-IP: ";
    body += html_escape(ip);
    body += "</p><h2>Gefundene Netze</h2>";
    body += networks;
    body += "<form method=\"post\" action=\"/wifi/save\"><label>SSID<input id=\"ssid\" name=\"ssid\" maxlength=\"63\" required value=\"";
    body += html_escape(saved_ssid);
    body += "\"></label><label>Passwort<input name=\"pass\" type=\"password\" maxlength=\"63\" value=\"";
    body += html_escape(saved_pass);
    body += "\"></label><button class=\"save\" type=\"submit\">Speichern und neu starten</button></form>"
        "<p><a href=\"/wifi\">Neu scannen</a> - <a href=\"/\">Zurueck</a></p></section></main>"
        "<script>document.querySelectorAll('.network').forEach(b=>b.addEventListener('click',()=>{document.getElementById('ssid').value=b.dataset.ssid;}));</script>"
        "</body></html>";

    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_send(req, body.c_str(), body.length());
}

static esp_err_t wifi_save_handler(httpd_req_t *req) {
    String body;
    body.reserve(req->content_len + 1);

    char chunk[128];
    int remaining = req->content_len;
    while (remaining > 0) {
        const int read = httpd_req_recv(req, chunk, std::min<int>(remaining, sizeof(chunk)));
        if (read <= 0) {
            return ESP_FAIL;
        }
        body.concat(chunk, read);
        remaining -= read;
    }

    const String ssid = form_value(body, "ssid");
    const String pass = form_value(body, "pass");
    if (ssid.length() == 0) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "SSID fehlt");
    }

    g_preferences.putString("ssid", ssid);
    g_preferences.putString("pass", pass);

    httpd_resp_set_type(req, "text/html");
    httpd_resp_sendstr(req, "<!doctype html><html><body><h1>WLAN gespeichert</h1><p>ESP startet neu...</p></body></html>");
    delay(500);
    ESP.restart();
    return ESP_OK;
}

static String build_sniffer_text() {
    std::lock_guard<std::mutex> lock(g_sniffer_mutex);
    String body;
    body.reserve(g_sniffer_lines.size() * 80);
    for (const auto &line : g_sniffer_lines) {
        body += line;
        body += "\n";
    }
    return body;
}

static esp_err_t sniffer_log_handler(httpd_req_t *req) {
    const String body = build_sniffer_text();
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_send(req, body.c_str(), body.length());
}

static esp_err_t sniffer_clear_handler(httpd_req_t *req) {
    std::lock_guard<std::mutex> lock(g_sniffer_mutex);
    g_sniffer_lines.clear();
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t sniffer_mode_handler(httpd_req_t *req) {
    char enabled[4] = {};
    const bool enable = query_value(req, "enabled", enabled, sizeof(enabled)) && strcmp(enabled, "1") == 0;
    g_preferences.putBool("sniff", enable);
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(req, R"HTML(<!doctype html><html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>ESP startet neu</title><style>body{margin:24px;background:#101418;color:#f3f7fa;font:15px Segoe UI,Arial,sans-serif}a{color:#6ec6ff}</style></head><body><p id="restartStatus" role="status">Modus gespeichert. ESP startet neu …</p><p><a href="/sniffer">Zur Sniffer-Seite</a></p><script>
setTimeout(async function reconnect(){
  document.getElementById('restartStatus').textContent='Warte auf den Neustart des ESP …';
  try{
    const controller=new AbortController();
    const timeout=setTimeout(()=>controller.abort(),2000);
    let response;
    try{response=await fetch('/api/status',{cache:'no-store',signal:controller.signal});}
    finally{clearTimeout(timeout);}
    if(response.ok){window.location.replace('/sniffer');return;}
  }catch{}
  setTimeout(reconnect,1500);
},3000);
</script></body></html>)HTML");
    delay(500);
    ESP.restart();
    return ESP_OK;
}

static esp_err_t sniffer_page_handler(httpd_req_t *req) {
    String body;
    body.reserve(2600);
    body += "<!doctype html><html lang=\"de\"><head><meta charset=\"UTF-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>Sniffer</title><style>body{margin:0;background:#101418;color:#f3f7fa;font-family:Segoe UI,Arial,sans-serif}.shell{width:min(1100px,calc(100vw - 24px));margin:18px auto}button,a{border:1px solid #394653;border-radius:8px;background:#24303a;color:#f3f7fa;padding:9px 12px;font:inherit;font-weight:700;text-decoration:none;cursor:pointer}.actions{display:flex;gap:8px;flex-wrap:wrap;margin:12px 0}.warn{color:#fff2cc}.ok{color:#67d483}textarea{width:100%;height:70vh;background:#0b1118;color:#dbeafe;border:1px solid #394653;border-radius:8px;padding:12px;font-family:Consolas,monospace;font-size:13px;box-sizing:border-box}</style></head>"
            "<body><main class=\"shell\"><h1>UART Sniffer</h1><p>";
    body += g_sniffer_mode ? "<strong class=\"ok\">Sniffer aktiv: GPIO16 und GPIO17 werden nur gelesen.</strong>" : "<strong class=\"warn\">Normalmodus aktiv: Firmware sendet weiter auf GPIO17.</strong>";
    body += "</p><div class=\"actions\"><a href=\"/api/sniffer-mode?enabled=1\">Sniffer aktivieren</a><a href=\"/api/sniffer-mode?enabled=0\">Normalmodus</a><button id=\"copy\">Log kopieren</button><button id=\"clear\">Loeschen</button><a href=\"/\">Zurueck</a></div><textarea id=\"log\" spellcheck=\"false\"></textarea>"
            "<script>async function load(){const r=await fetch('/api/sniffer-log',{cache:'no-store'});log.value=await r.text();log.scrollTop=log.scrollHeight}copy.onclick=async()=>{await load();log.select();document.execCommand('copy')};clear.onclick=async()=>{await fetch('/api/sniffer-clear',{cache:'no-store'});await load()};load();setInterval(load,1000);</script></main></body></html>";
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_send(req, body.c_str(), body.length());
}

static esp_err_t dynamic_log_start_handler(httpd_req_t *req) {
    char seconds_text[12] = {};
    uint32_t seconds = 300;
    if (query_value(req, "seconds", seconds_text, sizeof(seconds_text))) {
        const long parsed = strtol(seconds_text, nullptr, 10);
        if (parsed > 0) {
            seconds = std::min<uint32_t>(static_cast<uint32_t>(parsed), 86400);
        }
    }

    {
        std::lock_guard<std::mutex> lock(g_dynamic_log_mutex);
        g_dynamic_log_active = true;
        g_dynamic_log_start_ms = millis();
        g_dynamic_log_stop_ms = g_dynamic_log_start_ms + seconds * 1000UL;
        g_dynamic_log_lines = 0;
        g_dynamic_log_last_values.clear();
    }

    File file = LittleFS.open(DYNAMIC_LOG_PATH, "w");
    if (file) {
        file.print("ms,readCount,reg,value,status\n");
        file.close();
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t dynamic_log_stop_handler(httpd_req_t *req) {
    std::lock_guard<std::mutex> lock(g_dynamic_log_mutex);
    g_dynamic_log_active = false;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t dynamic_log_state_handler(httpd_req_t *req) {
    bool active;
    uint32_t elapsed;
    uint32_t remaining;
    uint32_t lines;
    {
        std::lock_guard<std::mutex> lock(g_dynamic_log_mutex);
        const uint32_t now = millis();
        if (g_dynamic_log_active && g_dynamic_log_stop_ms != 0 && static_cast<int32_t>(now - g_dynamic_log_stop_ms) >= 0) {
            g_dynamic_log_active = false;
        }
        active = g_dynamic_log_active;
        elapsed = g_dynamic_log_start_ms == 0 ? 0 : (now - g_dynamic_log_start_ms) / 1000;
        remaining = active && g_dynamic_log_stop_ms > now ? (g_dynamic_log_stop_ms - now) / 1000 : 0;
        lines = g_dynamic_log_lines;
    }

    char body[160];
    snprintf(body, sizeof(body),
             "{\"ok\":true,\"active\":%s,\"elapsed\":%lu,\"remaining\":%lu,\"lines\":%lu}",
             active ? "true" : "false",
             static_cast<unsigned long>(elapsed),
             static_cast<unsigned long>(remaining),
             static_cast<unsigned long>(lines));
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    return httpd_resp_sendstr(req, body);
}

static esp_err_t dynamic_log_data_handler(httpd_req_t *req) {
    File file = LittleFS.open(DYNAMIC_LOG_PATH, "r");
    if (!file) {
        httpd_resp_set_type(req, "text/csv");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
        return httpd_resp_sendstr(req, "ms,readCount,reg,value,status\n");
    }

    httpd_resp_set_type(req, "text/csv");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, max-age=0");
    char buffer[512];
    while (file.available()) {
        const size_t read = file.readBytes(buffer, sizeof(buffer));
        if (httpd_resp_send_chunk(req, buffer, read) != ESP_OK) {
            file.close();
            return ESP_FAIL;
        }
    }
    file.close();
    return httpd_resp_send_chunk(req, nullptr, 0);
}

static httpd_uri_t root_uri = {
    "/",
    HTTP_GET,
    root_handler,
    nullptr
};

static httpd_uri_t temps_uri = {
    "/temperaturen",
    HTTP_GET,
    root_handler,
    nullptr
};

static httpd_uri_t counters_uri = {
    "/zaehler",
    HTTP_GET,
    root_handler,
    nullptr
};

static httpd_uri_t comms_uri = {
    "/kommunikation",
    HTTP_GET,
    root_handler,
    nullptr
};

static httpd_uri_t system_uri = {
    "/system",
    HTTP_GET,
    root_handler,
    nullptr
};

static httpd_uri_t io_page_uri = {
    "/relais",
    HTTP_GET,
    root_handler,
    nullptr
};

static httpd_uri_t controller_uri = {
    "/regler",
    HTTP_GET,
    root_handler,
    nullptr
};

static httpd_uri_t status_uri = {
    "/api/status",
    HTTP_GET,
    status_handler,
    nullptr
};

static httpd_uri_t read_tech_uri = {
    "/api/read-tech",
    HTTP_GET,
    read_tech_handler,
    nullptr
};

static httpd_uri_t read_errors_uri = {
    "/api/read-errors",
    HTTP_GET,
    read_errors_handler,
    nullptr
};

static httpd_uri_t clear_error_memory_pc_uri = {
    "/api/clear-error-memory-pc",
    HTTP_POST,
    clear_error_memory_pc_handler,
    nullptr
};

static httpd_uri_t set_ww_pump_postrun_uri = {
    "/api/set-ww-pump-postrun",
    HTTP_POST,
    set_ww_pump_postrun_handler,
    nullptr
};

static httpd_uri_t set_display_1_uri = {
    "/api/set-display-1",
    HTTP_POST,
    set_display_1_handler,
    nullptr
};

static httpd_uri_t set_param_uri = {
    "/api/set-param",
    HTTP_POST,
    set_param_handler,
    nullptr
};

static httpd_uri_t read_clock_uri = {
    "/api/read-clock",
    HTTP_GET,
    read_clock_handler,
    nullptr
};

static httpd_uri_t set_clock_uri = {
    "/api/set-clock",
    HTTP_GET,
    set_clock_handler,
    nullptr
};

static httpd_uri_t read_service_uri = {
    "/api/read-service",
    HTTP_GET,
    read_service_handler,
    nullptr
};

static httpd_uri_t read_io_uri = {
    "/api/read-io",
    HTTP_GET,
    read_io_handler,
    nullptr
};

static httpd_uri_t communication_config_uri = {
    "/api/communication-config",
    HTTP_GET,
    communication_config_handler,
    nullptr
};

static httpd_uri_t communication_config_save_uri = {
    "/api/communication-config/save",
    HTTP_POST,
    communication_config_save_handler,
    nullptr
};

static httpd_uri_t mqtt_config_uri = {
    "/api/mqtt-config",
    HTTP_GET,
    mqtt_config_handler,
    nullptr
};

static httpd_uri_t mqtt_config_save_uri = {
    "/api/mqtt-config/save",
    HTTP_POST,
    mqtt_config_save_handler,
    nullptr
};

static httpd_uri_t css_uri = {
    "/style.css",
    HTTP_GET,
    css_handler,
    nullptr
};

static httpd_uri_t js_uri = {
    "/app.js",
    HTTP_GET,
    js_handler,
    nullptr
};

static httpd_uri_t wifi_config_uri = {
    "/wifi",
    HTTP_GET,
    wifi_config_handler,
    nullptr
};

static httpd_uri_t wifi_save_uri = {
    "/wifi/save",
    HTTP_POST,
    wifi_save_handler,
    nullptr
};

static httpd_uri_t sniffer_page_uri = {
    "/sniffer",
    HTTP_GET,
    sniffer_page_handler,
    nullptr
};

static httpd_uri_t sniffer_log_uri = {
    "/api/sniffer-log",
    HTTP_GET,
    sniffer_log_handler,
    nullptr
};

static httpd_uri_t sniffer_clear_uri = {
    "/api/sniffer-clear",
    HTTP_GET,
    sniffer_clear_handler,
    nullptr
};

static httpd_uri_t sniffer_mode_uri = {
    "/api/sniffer-mode",
    HTTP_GET,
    sniffer_mode_handler,
    nullptr
};

static httpd_uri_t dynamic_log_start_uri = {
    "/api/dynamic-log-start",
    HTTP_GET,
    dynamic_log_start_handler,
    nullptr
};

static httpd_uri_t dynamic_log_stop_uri = {
    "/api/dynamic-log-stop",
    HTTP_GET,
    dynamic_log_stop_handler,
    nullptr
};

static httpd_uri_t dynamic_log_state_uri = {
    "/api/dynamic-log-state",
    HTTP_GET,
    dynamic_log_state_handler,
    nullptr
};

static httpd_uri_t dynamic_log_data_uri = {
    "/api/dynamic-log-data",
    HTTP_GET,
    dynamic_log_data_handler,
    nullptr
};

static void start_websocket(void) {
    static const char *mandatory_headers[] = {"Cookie"};
    g_websocket.onValidateHttpHeader([](String name, String value) {
        return !name.equalsIgnoreCase("Cookie") || valid_session_cookie(value.c_str());
    }, mandatory_headers, 1);
    g_websocket.begin();
    g_websocket.onEvent([](uint8_t num, WStype_t type, uint8_t *, size_t) {
        if (type == WStype_CONNECTED) {
            String body = build_status_json();
            g_websocket.sendTXT(num, body);
        }
    });
    ESP_LOGI(TAG, "WebSocket started on port 81");
}

static void push_websocket_status(bool force = false) {
    if (g_websocket.connectedClients() == 0) return;
    const uint32_t now = millis();
    uint32_t readCount = 0;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        readCount = g_state.readCount;
    }
    if (!force && readCount == g_last_ws_read_count && now - g_last_ws_push_ms < 1000) {
        return;
    }
    if (!force && now - g_last_ws_push_ms < 250) {
        return;
    }
    String body = build_status_json();
    g_websocket.broadcastTXT(body);
    g_last_ws_push_ms = now;
    g_last_ws_read_count = readCount;
}

static void start_webserver(void) {
    httpd_handle_t server = nullptr;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = 56;
    config.stack_size = 8192; // HTTP serialization and the streaming fallback.

    ESP_ERROR_CHECK(httpd_start(&server, &config));
    static httpd_uri_t status_history_get_uri={"/api/status-history",HTTP_GET,status_history_handler,nullptr};
    static httpd_uri_t status_history_post_uri={"/api/status-history",HTTP_POST,status_history_handler,nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server,&status_history_get_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server,&status_history_post_uri));
    static httpd_uri_t backup_js_uri = {"/backup.js", HTTP_GET, backup_js_handler, nullptr};
    static httpd_uri_t backup_credentials_uri = {"/api/backup-credentials", HTTP_GET, backup_credentials_handler, nullptr};
    static httpd_uri_t restore_network_uri = {"/api/restore-network", HTTP_POST, restore_network_handler, nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server, &backup_js_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &backup_credentials_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &restore_network_uri));
    static httpd_uri_t schedules_snapshot_uri = {"/api/schedules-snapshot", HTTP_GET, schedules_snapshot_handler, nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server, &schedules_snapshot_uri));
    static httpd_uri_t service_page_uri = {"/service", HTTP_GET, root_handler, nullptr};
    static httpd_uri_t service_points_uri = {"/api/service-points", HTTP_GET, service_points_handler, nullptr};
    static httpd_uri_t service_point_read_uri = {"/api/service-point", HTTP_GET, service_point_read_handler, nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server, &service_page_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &service_points_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &service_point_read_uri));
    static httpd_uri_t read_changes_uri = {"/api/read-change-counters", HTTP_GET, read_change_counters_handler, nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server, &read_changes_uri));
    static httpd_uri_t read_setpoints_uri = {"/api/read-setpoints", HTTP_GET, read_setpoints_handler, nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server, &read_setpoints_uri));
    static httpd_uri_t ww_schedule_read_uri = {"/api/ww-schedule", HTTP_GET, ww_schedule_handler, nullptr};
    static httpd_uri_t ww_schedule_write_uri = {"/api/ww-schedule", HTTP_POST, ww_schedule_handler, nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server, &ww_schedule_read_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &ww_schedule_write_uri));
    static httpd_uri_t zone1_schedule_read_uri = {"/api/zone1-schedule", HTTP_GET, ww_schedule_handler, nullptr};
    static httpd_uri_t zone1_schedule_write_uri = {"/api/zone1-schedule", HTTP_POST, ww_schedule_handler, nullptr};
    ESP_ERROR_CHECK(register_authenticated_uri(server, &zone1_schedule_read_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &zone1_schedule_write_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &root_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &temps_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &counters_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &comms_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &system_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &io_page_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &controller_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &status_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &read_tech_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &read_errors_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &clear_error_memory_pc_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &set_ww_pump_postrun_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &set_display_1_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &set_param_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &read_clock_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &set_clock_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &read_service_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &read_io_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &communication_config_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &communication_config_save_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &mqtt_config_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &mqtt_config_save_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &css_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &js_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &wifi_config_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &wifi_save_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &sniffer_page_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &sniffer_log_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &sniffer_clear_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &sniffer_mode_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &dynamic_log_start_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &dynamic_log_stop_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &dynamic_log_state_uri));
    ESP_ERROR_CHECK(register_authenticated_uri(server, &dynamic_log_data_uri));
    ESP_LOGI(TAG, "Webserver started on port 80");
}

}  // namespace

void setup()
{
    Serial.begin(115200);

    if (!LittleFS.begin(true)) {
        ESP_LOGE(TAG, "LittleFS mount failed");
    }
    g_history_boot=esp_random();
    append_status_history("ESP32","Steuerung gestartet",false);

    cache_web_assets();
    wifi_start();
    start_web_auth();
    mqtt_start();
    g_sniffer_mode = g_preferences.getBool("sniff", false);
    start_ota();
    initialize_register_values();
    start_uart_reader();
    if (g_sniffer_mode) {
        {
            std::lock_guard<std::mutex> lock(g_sniffer_mutex);
            g_sniffer_lines.push_back("0 INFO: sniffer enabled, GPIO16=RX16 GPIO17=RX17");
        }
        start_sniffer_tx_reader();
    } else {
        start_elesta_poll();
    }
    start_webserver();
    start_websocket();

    Serial.println("Heizung firmware is running");
}

void loop()
{
    ArduinoOTA.handle();
    mqtt_loop();
    g_websocket.loop();
    push_websocket_status();
    handle_ap_timeout();
    delay(10);
}
