#define LGFX_USE_V1
#include "Arduino.h"
#include <LovyanGFX.hpp>
#include <lvgl.h>
#include <string.h>
#include <Preferences.h>
#include <Ticker.h>
#include "main.h"
#include <ui.h>
#include "esp_heap_caps.h"
#include <WiFi.h>
#include <ElegantOTA.h>
#include <WebServer.h>


#define obdSerial Serial0

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 _panel_instance;
  lgfx::Light_PWM _light_instance;
  lgfx::Bus_SPI _bus_instance;

public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI;
      cfg.spi_mode = 0;
      cfg.freq_write = 80000000;
      cfg.freq_read = 20000000;
      cfg.spi_3wire = true;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = SCLK;
      cfg.pin_mosi = MOSI;
      cfg.pin_miso = MISO;
      cfg.pin_dc = DC;

      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();

      cfg.pin_cs = CS;
      cfg.pin_rst = RST;
      cfg.pin_busy = -1;

      cfg.memory_width = WIDTH;
      cfg.memory_height = HEIGHT;
      cfg.panel_width = WIDTH;
      cfg.panel_height = HEIGHT;
      cfg.offset_x = OFFSET_X;
      cfg.offset_y = OFFSET_Y;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = false;
      cfg.invert = true;
      cfg.rgb_order = RGB_ORDER;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;

      _panel_instance.config(cfg);
    }

    {
      auto cfg = _light_instance.config();

      cfg.pin_bl = BL;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 1;

      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }
    
    setPanel(&_panel_instance);
  }
};


//const char* ssid = "U Zirafy";
//const char* password = "16985360";
const char* ssid = "ElegantOTA";
const char* password = "12345678";


WebServer server(80);  // Web server pro OTA

LGFX tft;
Preferences prefs;
Ticker tick;
Ticker valueUpdateTicker;

lv_obj_t *home_screen;
lv_obj_t *rucicka;
lv_obj_t *value_label;
lv_obj_t *value_label2;
lv_obj_t *ui_Panel1;
lv_obj_t *wifi_screen;
lv_obj_t* label_wifi;

static const uint32_t screenWidth = WIDTH;
static const uint32_t screenHeight = HEIGHT;
lv_color_t black = lv_color_make(0, 0, 0);

unsigned long lastRequestTime_05 = 0;
unsigned long lastRequestTime_RV = 0;
const unsigned long requestInterval_05 = 8350;
const unsigned long requestInterval_RV = 5000;

unsigned long responseStartTime = 0;
bool waitingForResponse = false;
String currentRequest = "";
String responseBuffer = "";

int value_0B = -1;
int value_05 = -1;
float batteryVoltage = 0.0;
int MAP = 0;
int TMP = 0;
String TMPs = "";
String Volts = "";
String IPadresa = "";


// Fronta příkazů k odeslání
enum OBDState {
  IDLE,
  WAITING_010B,
  WAITING_0105,
  WAITING_RV
};

OBDState state = IDLE;

// Buffer
#define LVGL_BUFFER_ALIGN 32
const unsigned int lvBufferSize = screenWidth * 80;
uint8_t* lvBuffer1;
uint8_t* lvBuffer2;

// ticker every 1ms
void lv_tick_task() 
{
  lv_tick_inc(1); // every 1 ms
}

void my_disp_flush(lv_display_t *display, const lv_area_t *area, unsigned char *data) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;
  lv_draw_sw_rgb565_swap(data, w * h);

  tft.startWrite();
  tft.pushImageDMA(area->x1, area->y1, w, h, (uint16_t *)data);
  tft.endWrite();

  lv_disp_flush_ready(display); // důležité pro synchronizaci
}

void screenBrightness(uint8_t value)
{
  tft.setBrightness(value);
}

void create_value_label() 
{
  value_label = lv_label_create(home_screen);
  lv_obj_set_width(value_label, LV_SIZE_CONTENT);   /// 1
  lv_obj_set_height(value_label, LV_SIZE_CONTENT);    /// 1
  lv_obj_set_x(value_label, 77);
  lv_obj_set_y(value_label, 29);
  lv_obj_set_align(value_label, LV_ALIGN_CENTER);
  lv_label_set_text(value_label, "-- *C");
  lv_obj_set_style_text_color(value_label, lv_color_hex(0xD74B00), LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_text_opa(value_label, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_text_align(value_label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_text_font(value_label, &ui_font_Gears, LV_PART_MAIN | LV_STATE_DEFAULT);
}

void create_value_label2() 
{
  value_label2 = lv_label_create(home_screen);
  lv_obj_set_width(value_label2, LV_SIZE_CONTENT);   /// 1
  lv_obj_set_height(value_label2, LV_SIZE_CONTENT);    /// 1
  lv_obj_set_x(value_label2, 74);
  lv_obj_set_y(value_label2, 56);
  lv_obj_set_align(value_label2, LV_ALIGN_CENTER);
  lv_label_set_text(value_label2, "--.- V");
  lv_obj_set_style_text_color(value_label2, lv_color_hex(0xD74B00), LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_text_opa(value_label2, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_text_align(value_label2, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_text_font(value_label2, &ui_font_Gears, LV_PART_MAIN | LV_STATE_DEFAULT);
}

void create_panel() 
{
  ui_Panel1 = lv_obj_create(home_screen);
  lv_obj_set_width(ui_Panel1, 100);
  lv_obj_set_height(ui_Panel1, 70);
  lv_obj_set_x(ui_Panel1, 81);
  lv_obj_set_y(ui_Panel1, 42);
  lv_obj_set_align(ui_Panel1, LV_ALIGN_CENTER);
  lv_obj_remove_flag(ui_Panel1, LV_OBJ_FLAG_SCROLLABLE);      /// Flags
  lv_obj_set_style_bg_color(ui_Panel1, lv_color_hex(0x091E33), LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_bg_opa(ui_Panel1, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_border_color(ui_Panel1, lv_color_hex(0x7F4F4F), LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_border_opa(ui_Panel1, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
}

void animate_rucicka_to_angle(lv_obj_t* rucicka, int new_angle_deg) 
{
  int32_t current_angle = lv_image_get_rotation(rucicka);

  // LVGL používá úhly ve stovkách stupňů (např. 90° = 9000)
  int32_t target_angle = new_angle_deg;

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, rucicka);
  lv_anim_set_values(&a, current_angle, target_angle);
  lv_anim_set_time(&a, 200); // 100 ms animace
  lv_anim_set_exec_cb(&a, [](void* obj, int32_t v) {
  lv_image_set_rotation((lv_obj_t*)obj, v);
  });
  // Přidání easingové křivky pro plynulejší pohyb
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  lv_anim_start(&a);
}

void add_rucicka() {

  rucicka = lv_image_create(home_screen);
  lv_image_set_src(rucicka, &ui_img_rucicka_knob_png);
  lv_obj_set_width(rucicka, LV_SIZE_CONTENT);   /// 240
  lv_obj_set_height(rucicka, LV_SIZE_CONTENT);    /// 240
  lv_obj_set_align(rucicka, LV_ALIGN_CENTER);
  lv_obj_add_flag(rucicka, LV_OBJ_FLAG_CLICKABLE);     /// Flags
  lv_obj_remove_flag(rucicka, LV_OBJ_FLAG_SCROLLABLE);      /// Flags
  lv_image_set_rotation(rucicka, 2490);

}

void make_home_screen() {
  home_screen = lv_obj_create(NULL);

  lv_obj_set_style_bg_color(home_screen, black, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(home_screen, LV_OPA_COVER, LV_PART_MAIN);

  lv_obj_t* bg_img = lv_img_create(home_screen);
  lv_img_set_src(bg_img, &ui_img_pozadi3a_png);
  lv_obj_align(bg_img, LV_ALIGN_CENTER, 0, 0);
  lv_obj_clear_flag(bg_img, LV_OBJ_FLAG_CLICKABLE);

  create_panel();
  create_value_label();
  create_value_label2();
  add_rucicka();
  
}

void make_wifi_screen() {

  wifi_screen = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(wifi_screen, black, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(wifi_screen, LV_OPA_COVER, LV_PART_MAIN);

  label_wifi = lv_label_create(wifi_screen);
  lv_label_set_text(label_wifi, "SEARCHING:\n\nSSID: ElegantOTA\n\npass: 12345678");
  lv_obj_set_style_text_color(label_wifi, lv_color_hex(0xD74B00), LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_x(label_wifi, 0);
  lv_obj_set_y(label_wifi, 0);
  lv_obj_set_align(label_wifi, LV_ALIGN_CENTER);
  lv_obj_set_style_text_align(label_wifi, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
}

void sendOBDRequest(const String& request) {
  obdSerial.print(request);
  obdSerial.print("\r");
  responseBuffer = "";
  responseStartTime = millis();
  waitingForResponse = true;
  currentRequest = request;
  Serial.printf("Odesílám: %s\n", request.c_str());
}

void processResponse(const String& response) 
{
 
  if (response.startsWith("410B")) {
    String hexByte = response.substring(4, 6);
    int value = strtol(hexByte.c_str(), nullptr, 16);
    value_0B = value;
    MAP = round(1815 + ((2492 - 1815) / 101.0) * value_0B);
    Serial.printf("410B hodnota: %d\n", value_0B);
    state = IDLE;
    animate_rucicka_to_angle(rucicka, MAP);
  } else if (response.startsWith("4105")) {
    String hexByte = response.substring(4, 6);
    int value = strtol(hexByte.c_str(), nullptr, 16);
    value_05 = value;
    TMP = round(value_05 - 40);
    TMPs = String(TMP) + " *C";
    lv_label_set_text(value_label, TMPs.c_str());
    Serial.printf("4105 hodnota: %d\n", value_05);
    state = IDLE;
  } else if (state == WAITING_RV) {
    // Zpracuj napětí, např. "12.4V>"
    int vIndex = response.indexOf('V');
    if (vIndex > 0) {
      String voltageStr = response.substring(0, vIndex);
      batteryVoltage = voltageStr.toFloat();
      Volts = String(batteryVoltage, 1) + " V";
      Serial.printf("Napětí baterie: %.2f V\n", batteryVoltage);
      lv_label_set_text(value_label2, Volts.c_str());
    } else {
      Serial.printf("Neplatná odpověď RV: %s\n", response.c_str());
    }
    state = IDLE;
  } else {
    // Pokud žádná podmínka nebyla splněna
    state = IDLE;
  }

  
}

void checkResponse() {
  while (obdSerial.available()) {
    char c = obdSerial.read();
    responseBuffer += c;

    if (c == '>') {
      responseBuffer.trim();  // trim() remove spaces \r \n 
      processResponse(responseBuffer);
      responseBuffer = "";
      waitingForResponse = false;
      return;
    }
  }

  // Timeout
  if (waitingForResponse && millis() - responseStartTime > 400) {
    Serial.println("Timeout odpovědi");
    while (obdSerial.available()) obdSerial.read(); //buffer flush
    waitingForResponse = false;
    state = IDLE; // Ready to send another 010B
    responseBuffer = "";
  }
}

void elmInit()
{
  lv_label_set_text(label_wifi, "Inicializuji ELM:\n\n\n\n\n");
  lv_timer_handler();
  
  obdSerial.begin(38400);
  delay(2000);

  lv_label_set_text(label_wifi, "Inicializuji ELM:\n\nATZ...      OK\n\n\n");
  lv_timer_handler();

  obdSerial.print("AT Z\r");
  delay(3000);

  lv_label_set_text(label_wifi, "Inicializuji ELM:\n\nATZ...      OK\nATE0...    OK\n\n");
  lv_timer_handler();

  obdSerial.print("ATE0\r");
  delay(300);

  lv_label_set_text(label_wifi, "Inicializuji ELM:\n\nATZ...      OK\nATE0...    OK\nATS0...    OK\n");
  lv_timer_handler();

  obdSerial.print("ATS0\r");
  delay(300);

  lv_label_set_text(label_wifi, "Inicializuji ELM:\n\nATZ...      OK\nATE0...    OK\nATS0...    OK\nATSP6...  OK");
  lv_timer_handler();

  obdSerial.print("ATSP6\r");
  delay(1000);
  

}



void setup() 
{

  Serial.begin(9600);


  tft.init();
  tft.initDMA();
  tft.startWrite();
  tft.fillScreen(TFT_BLACK);
  tft.setRotation(0);
  lv_init();


  lvBuffer1 = (uint8_t*) heap_caps_aligned_alloc(LVGL_BUFFER_ALIGN, lvBufferSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  lvBuffer2 = (uint8_t*) heap_caps_aligned_alloc(LVGL_BUFFER_ALIGN, lvBufferSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);

  static auto *lvDisplay = lv_display_create(screenWidth, screenHeight);
  lv_display_set_color_format(lvDisplay, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(lvDisplay, my_disp_flush);
  lv_display_set_buffers(lvDisplay, lvBuffer1, lvBuffer2, lvBufferSize, LV_DISPLAY_RENDER_MODE_PARTIAL);

  tick.attach_ms(1, lv_tick_task);

  screenBrightness(100);

  make_wifi_screen();
  lv_scr_load(wifi_screen);       // Nahraj obrazovku
  lv_timer_handler();            // Vynucený render
  delay(10);

  Serial.println("Inicializuji WiFi...");

  bool connected = false;
  for (int attempt = 1; attempt <= 3; ++attempt) {
    WiFi.begin(ssid, password);
    Serial.printf("Pokus o připojení #%d\n", attempt);
    delay(2000);

    if (WiFi.status() == WL_CONNECTED) {
      connected = true;
      break;
    }
  }

  if (connected) {
    Serial.print("Připojeno k WiFi: ");
    Serial.println(WiFi.localIP());

    server.on("/", []() {
    String html = "<!DOCTYPE html><html><head><meta charset='utf-8'><title>OTA</title></head>"
                "<body style='background-color:#000000;color:#ffffff;font-family:sans-serif;text-align:center;margin-top:50px;'>"
                "<h1>ElegantOTA Demo</h1>"
                "<p><a href=\"/update\" style='font-size:20px;'>Klikni sem pro aktualizaci firmware</a></p>"
                "</body></html>";
    server.send(200, "text/html", html);
    });

    IPadresa = "Wifi connected\n\nWaiting for Update\n\n" + WiFi.localIP().toString();
    lv_label_set_text(label_wifi, IPadresa.c_str());
    lv_timer_handler();

    server.begin();
    ElegantOTA.begin(&server);    // Inicializace ElegantOTA
    Serial.println("Čekám na OTA aktualizaci...");

    while (true) {
      server.handleClient();      // Čekej pouze na update
      delay(1);
    }
  } else {
    Serial.println("WiFi připojení selhalo. Pokračuji bez OTA...");
    WiFi.mode(WIFI_OFF);
    Serial.println("WiFi Off");
  }


  delay(10); 

  elmInit();

  make_home_screen();
  lv_scr_load(home_screen);




}




void loop() {
  lv_timer_handler();
  delay(1);

  
  checkResponse();

  unsigned long now = millis();

  if (!waitingForResponse && state == IDLE) {
    if (millis() - lastRequestTime_05 >= requestInterval_05) {
      sendOBDRequest("0105");
      lastRequestTime_05 = millis();
      state = WAITING_0105;
    }
    else if (millis() - lastRequestTime_RV >= requestInterval_RV) {
      sendOBDRequest("ATRV");
      lastRequestTime_RV = millis();
      state = WAITING_RV;
    }
    else {
      sendOBDRequest("010B");
      state = WAITING_010B;
    }
  }





}