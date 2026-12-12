#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>
#include <unordered_map> 
#include "module_utils.h"

#include "main_config.h"
#include "endpoint_types.h"
#include "endpoint_packet.h"
#include "wifi_utils.h"
#include "mem_utils.h"

#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <AsyncJson.h>

#include "module_http.h"
#include "endpoint_esp32.h"
#include "endpoint_gpio.h"
#include "endpoint_wire.h"
#ifdef _MCP_ENABLE_
#include "endpoint_mcp.h"
#endif
#ifdef _PREFS_ENABLE_
#include "endpoint_prefs.h"
#endif
#ifdef _LEDC_ENABLE_
#include "endpoint_ledc.h"
#endif
#ifdef _RTC_ENABLE_
#include "endpoint_rtc.h"
#endif
#ifdef _IMU_ENABLE_
#include "endpoint_imu.h"
#endif
#ifdef _SD_ENABLE_
#include "endpoint_sd.h"
#endif
#ifdef _LCD_ENABLE_
#include "endpoint_lcd.h"
#endif
#ifdef _WEBSOCKET_ENABLE_
#include "module_websocket.h"
#endif

static AsyncWebServer server(HTTP_PORT);
#ifdef _WEBSOCKET_ENABLE_
static AsyncWebSocket ws("/ws");
#endif

static std::unordered_map<std::string, EndpointEntry*> endpoint_list;
static bool isRunning = false;

static uint8_t *g_content_buffer = NULL;
static size_t g_content_size = 0;
static char *g_content_type = NULL;
 
long packet_clear_content(void){
  if (g_content_buffer != NULL) {
    utils_mem_free(g_content_buffer);
    g_content_buffer = NULL;
    g_content_size = 0;
  }
  if (g_content_type != NULL) {
    free(g_content_type);
    g_content_type = NULL;
  }

  return 0;
}

long packet_set_content(const uint8_t *p_data, size_t len, const char *content_type)
{
  if (g_content_buffer != NULL) {
    utils_mem_free(g_content_buffer);
    g_content_buffer = NULL;
    g_content_size = 0;
  }
  if (g_content_type != NULL) {
    free(g_content_type);
    g_content_type = NULL;
  }
  g_content_buffer = (uint8_t*)utils_mem_alloc(len);
  if (g_content_buffer == NULL)
    return -1;
  memcpy(g_content_buffer, p_data, len);
  g_content_size = len;

  g_content_type = strdup(content_type);
  if (g_content_type == NULL) {
    utils_mem_free(g_content_buffer);
    g_content_buffer = NULL;
    g_content_size = 0;
    return -1;
  }
  
  return 0;
}

void packet_listEndpoints(JsonArray arr)
{
  for( auto &kv : endpoint_list )
    arr.add(kv.first.c_str());
}

void packet_appendEntry(EndpointEntry *tables, int num_of_entry)
{
  for(int i = 0 ; i < num_of_entry ; i++ )
    endpoint_list[tables[i].name] = &tables[i];
}

long packet_execute(const char *endpoint, const JsonObject& params, const JsonObject& responseResult)
{
  std::unordered_map<std::string, EndpointEntry*>::iterator itr = endpoint_list.find(endpoint);
  if( itr != endpoint_list.end() ){
    EndpointEntry *entry = itr->second;
    long ret = entry->impl((JsonObject&)params, (JsonObject&)responseResult, entry->magic);
    return ret;
  }

  Serial.println("endpoint not found");
  return -1;
}

static void notFound(AsyncWebServerRequest *request)
{
  if (request->method() == HTTP_OPTIONS){
    request->send(200);
#ifdef _MCP_ENABLE_
  }else if( request->url().startsWith("/mcp") ){
    Serial.printf("notFound(mcp): method=%s url=%s content-type=%s\n", request->methodToString(), request->url().c_str(), request->contentType().c_str());
    request->send(404, "text/plain", "mcp: handler not matched");
#endif
  }else{
#ifdef STATIC_REDIRECT_PAGE
    String url(STATIC_REDIRECT_PAGE);
    IPAddress address = WiFi.localIP();
    url += "?base_url=http%3A%2F%2F" + String(address[0]) + "." + String(address[1]) + "." + String(address[2]) + "." + String(address[3]);
    request->redirect(url);
#else
    request->send(404);
#endif
  }
}

static AsyncJsonResponse* makeErrorResponse(const char *message, const char *endpoint){
  AsyncJsonResponse *response = new AsyncJsonResponse(false);
  const JsonObject& responseResult = response->getRoot();
  responseResult["status"] = "NG";
  if( endpoint != NULL )
    responseResult["endpoint"] = (char*)endpoint;
  if( message != NULL )
  responseResult["message"] = (char*)message;
  response->setLength();
  return response;
}

long packet_initialize(void)
{
  packet_appendEntry(esp32_table, num_of_esp32_entry);
  packet_appendEntry(gpio_table, num_of_gpio_entry);
  packet_appendEntry(wire_table, num_of_wire_entry);
#ifdef _PREFS_ENABLE_
  packet_appendEntry(prefs_table, num_of_prefs_entry);
#endif
#ifdef _LEDC_ENABLE_
  packet_appendEntry(ledc_table, num_of_ledc_entry);
#endif
#ifdef _RTC_ENABLE_
  packet_appendEntry(rtc_table, num_of_rtc_entry);
#endif
#ifdef _IMU_ENABLE_
  packet_appendEntry(imu_table, num_of_imu_entry);
#endif
#ifdef _SD_ENABLE_
  packet_appendEntry(sd_table, num_of_sd_entry);
#endif
#ifdef _LCD_ENABLE_
  packet_appendEntry(lcd_table, num_of_lcd_entry);
#endif

  AsyncCallbackJsonWebHandler *handler = new AsyncCallbackJsonWebHandler("/endpoint", [](AsyncWebServerRequest *request, JsonVariant &json) {
    bool sem = xSemaphoreTake(binSem, portMAX_DELAY);
    const JsonObject& jsonObj = json.as<JsonObject>();
    const char *endpoint = jsonObj["endpoint"];
    const JsonObject& params = jsonObj["params"];
    if( endpoint == NULL || params.isNull()){
      AsyncJsonResponse *response = makeErrorResponse("invalid format", endpoint);
      request->send(response);
      if( sem )
        xSemaphoreGive(binSem);
      return;
    }

//    AsyncJsonResponse *response = new AsyncJsonResponse(false, PACKET_JSON_DOCUMENT_SIZE);
    AsyncJsonResponse *response = new AsyncJsonResponse(false);
    const JsonObject& responseResult = response->getRoot();
    responseResult["status"] = "OK";
    responseResult["endpoint"] = (char*)endpoint;
    long ret = packet_execute(endpoint, params, responseResult);
    if( ret != 0 ){
      responseResult.clear();
      responseResult["status"] = "NG";
      responseResult["endpoint"] = (char*)endpoint;
      responseResult["message"] = "unknown";
    }
    response->setLength();
    request->send(response);
    if( sem )
      xSemaphoreGive(binSem);
  });
  handler->setMethod(HTTP_POST);
  server.addHandler(handler);

#ifdef _MCP_ENABLE_
  server.addHandler(mcp_createHandler());
#endif

  AsyncCallbackJsonWebHandler *handler_customCall = new AsyncCallbackJsonWebHandler("/customcall_post", [](AsyncWebServerRequest *request, JsonVariant &json) {
    const JsonObject& jsonObj = json.as<JsonObject>();
//    AsyncJsonResponse *response = new AsyncJsonResponse(false, PACKET_JSON_DOCUMENT_SIZE);
    if( !http_isWaitRequest() ){
      AsyncJsonResponse *response = makeErrorResponse("not waiting", "/customcall");
      request->send(response);
      return;
    }
    http_delegateRequest(request, (const char*)jsonObj["message"]);
  });
  handler_customCall->setMethod(HTTP_POST);
  server.addHandler(handler_customCall);

  server.on("/customcall_get", HTTP_GET, [](AsyncWebServerRequest* request){
    const AsyncWebParameter *p = request->getParam("message");
    if( !http_isWaitRequest() ){
      AsyncJsonResponse *response = makeErrorResponse("not waiting", "/customcall");
      request->send(response);
      return;
    }
    http_delegateRequest(request, (p != NULL) ? p->value().c_str() : NULL);
  });

  server.on("/content", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (g_content_buffer == NULL || g_content_size == 0) {
      request->send(503, "text/plain", "No content available");
      return;
    }
    AsyncResponseStream *response = request->beginResponseStream(g_content_type);
    response->write(g_content_buffer, g_content_size);
    request->send(response);
  });

  DefaultHeaders::Instance().addHeader("Access-Control-Allow-Origin", "*");
  DefaultHeaders::Instance().addHeader("Access-Control-Allow-Headers", "*");
#ifdef ENABLE_STATIC_WEB_PAGE
  server.serveStatic("/", LittleFS, "/html/").setDefaultFile("index.html");
#endif
  server.onNotFound(notFound);

#ifdef _WEBSOCKET_ENABLE_
  ws.onEvent(onWebsocketEvent);
  server.addHandler(&ws);
#endif

  return 0;
}

long packet_open(void)
{
  if( !wifi_is_connected() )
    return -1;

  if( isRunning )
    return 0;

  if (!MDNS.begin(MDNS_NAME)){
    Serial.println("MDNS.begin error");
  }else{
    Serial.printf("MDNS_NAME: %s\n", MDNS_NAME);
    MDNS.addService("http", "tcp", HTTP_PORT);
    Serial.printf("serivce_name: %s, TCP_PORT: %d\n", "http", HTTP_PORT);
  }

  server.begin();
  isRunning = true;
  
  return 0;
}

long packet_close(void)
{
  if( !isRunning )
    return 0;

  server.end();
  MDNS.end();

  return 0;
}

long packet_isRunning(void)
{
  return isRunning;
}
