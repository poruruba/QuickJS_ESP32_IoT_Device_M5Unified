#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <AsyncJson.h>

#include "main_config.h"

#ifdef _MCP_ENABLE_

#include "endpoint_types.h"
#include "endpoint_packet.h"
#include "endpoint_mcp.h"
#include "module_http.h"
#include "quickjs.h"

#define MCP_PROTOCOL_VERSION "2025-03-26"
#define MCP_TOOL_ECHO_NAME         "call_custom"
#define MCP_TOOL_ECHO_DESCRIPTION  "Custom call back the text"
#define MCP_TOOL_ECHO_SCHEMA       R"({"type":"object"})"

static const char MCP_STATIC_TOOLS[] = R"([
  {
    "name": "list_endpoints",
    "description": "List available endpoint names",
    "inputSchema": { "type": "object" }
  },
  {
    "name": "call_endpoint",
    "description": "Call an endpoint with params and return its result",
    "inputSchema": {
      "type": "object",
      "properties": {
        "endpoint": { "type": "string" },
        "params": { "type": "object" }
      },
      "required": ["endpoint"]
    }
  },
  {
    "name": "download_jscode",
    "description": "Download the main JavaScript source code from the device",
    "inputSchema": { "type": "object" }
  },
  {
    "name": "upload_jscode",
    "inputSchema": {
      "type": "object",
      "properties": {
        "code": { "type": "string", "description": "JavaScript source code" }
      },
      "required": ["code"]
    }
  },
  {
    "name": "restart_jscode",
    "description": "Restart the JavaScript script on the device. The device itself is not rebooted.",
    "inputSchema": { "type": "object" }
  },
  {
    "name": "reboot_device",
    "description": "Reboot the device",
    "inputSchema": { "type": "object" }
  }
])";

static char *gp_mcp_schema = NULL;
// sample schema
// {
//   type: "object",
//   properties: {
//     text: { type: "string", description: "text to echo" },
//     count: { type: "integer", description: "repeat count" }
//   },
//   required: ["text"]
// }

long set_mcp_call_schema(const char *p_schema )
{
  char *p_copy = strdup(p_schema);
  if( p_copy == NULL )
    return -1;   // 失敗時は以前の設定を維持
  if( gp_mcp_schema != NULL )
    free(gp_mcp_schema);
  gp_mcp_schema = p_copy;

  return 0;
}

void clear_mcp_call_schema(void)
{
  if( gp_mcp_schema != NULL ){
    free(gp_mcp_schema);
    gp_mcp_schema = NULL;
  }
}

static void mcp_setId(JsonVariant root, JsonVariant id)
{
  if( id.is<const char*>() )
    root["id"] = String((const char*)id);
  else if( id.is<long>() )
    root["id"] = id.as<long>();
  else
    root["id"] = (char*)NULL;
}

static void mcp_sendError(AsyncWebServerRequest *request, JsonVariant id, int code, const char *message)
{
  AsyncJsonResponse *response = new AsyncJsonResponse(false);
  JsonVariant root = response->getRoot();
  root["jsonrpc"] = "2.0";
  mcp_setId(root, id);
  JsonObject error = root["error"].to<JsonObject>();
  error["code"] = code;
  error["message"] = message;
  response->setLength();
  request->send(response);
}

static void mcp_toolsList(JsonVariant root)
{
  JsonObject result = root["result"].to<JsonObject>();
  deserializeJson(result["tools"], MCP_STATIC_TOOLS);
  JsonArray tools = result["tools"];

  // 最大サイズは実行時に決まるので、末尾のupload_jscodeの説明だけここで設定する
  tools[tools.size() - 1]["description"] = String("Upload the main JavaScript source code to the device (max ")
    + get_jscode_max_size() + " bytes) and restart it";

  JsonObject tool = tools.add<JsonObject>();
  tool["name"] = MCP_TOOL_ECHO_NAME;
  tool["description"] = MCP_TOOL_ECHO_DESCRIPTION;
  const char *schemaStr = (gp_mcp_schema != NULL) ? gp_mcp_schema : MCP_TOOL_ECHO_SCHEMA;
  JsonDocument doc;
  if( deserializeJson(doc, schemaStr) == DeserializationError::Ok )
    tool["inputSchema"] = doc.as<JsonVariant>();   // 深いコピー
  else
    tool["inputSchema"].to<JsonObject>()["type"] = "object";
}

static void mcp_toolsCall(JsonVariant root, JsonObject params)
{
  const char *name = params["name"];
  JsonObject result = root["result"].to<JsonObject>();
  bool isError = false;
  String text;

  if( name != NULL && strcmp(name, "list_endpoints") == 0 ){
    JsonObject sc = result["structuredContent"].to<JsonObject>();
    packet_listEndpoints(sc["endpoints"].to<JsonArray>());
    serializeJson(sc, text);
  }else
  if( name != NULL && strcmp(name, "call_endpoint") == 0 ){
    JsonObject args = params["arguments"];
    const char *endpoint = args["endpoint"];
    JsonObject epParams = args["params"];
    if( endpoint == NULL ){
      isError = true;
      text = "endpoint is required";
    }else{
      if( epParams.isNull() )
        epParams = args["params"].to<JsonObject>();
      JsonObject sc = result["structuredContent"].to<JsonObject>();
      long ret = packet_execute(endpoint, epParams, sc);
      if( ret != 0 ){
        isError = true;
        result.remove("structuredContent");
        text = "endpoint execution failed";
      }else{
        serializeJson(sc, text);
      }
    }
  }else
  if( name != NULL && strcmp(name, "upload_jscode") == 0 ){
    const char *code = params["arguments"]["code"];
    if( code == NULL ){
      isError = true;
      text = "code is required";
    }else if( strlen(code) > get_jscode_max_size() ){
      isError = true;
      text = String("code is too large (max ") + get_jscode_max_size() + " bytes)";
    }else{
      JsonDocument req, res;
      req["code"] = code;
      long ret = packet_execute("/code-upload", req.as<JsonObject>(), res.to<JsonObject>());
      if( ret != 0 ){
        isError = true;
        text = "upload failed";
      }else{
        text = "uploaded main script. restarting";
      }
    }
  }else
  if( name != NULL && strcmp(name, "download_jscode") == 0 ){
    JsonDocument req, res;
    long ret = packet_execute("/code-download", req.to<JsonObject>(), res.to<JsonObject>());
    if( ret != 0 ){
      isError = true;
      text = "download failed";
    }else{
      text = res["result"].as<String>();
    }
  }else
  if( name != NULL && (strcmp(name, "restart_jscode") == 0 || strcmp(name, "reboot_device") == 0) ){
    bool reboot = strcmp(name, "reboot_device") == 0;
    JsonDocument req, res;
    long ret = packet_execute(reboot ? "/reboot" : "/restart", req.to<JsonObject>(), res.to<JsonObject>());
    if( ret != 0 ){
      isError = true;
      text = reboot ? "reboot failed" : "restart failed";
    }else{
      text = reboot ? "rebooting" : "restarting";
    }
  }else
  if( name == NULL || strcmp(name, MCP_TOOL_ECHO_NAME) != 0 ){
    isError = true;
    text = "unknown tool";
  }else
  {
    isError = true;
    text = "not waiting";
  }
  JsonObject content = result["content"].to<JsonArray>().add<JsonObject>();
  content["type"] = "text";
  content["text"] = text;
  result["isError"] = isError;
}

void mcp_handleRequest(AsyncWebServerRequest *request, JsonVariant &json)
{
  JsonObject jsonObj = json.as<JsonObject>();
  if( jsonObj.isNull() ){
    mcp_sendError(request, JsonVariant(), -32700, "Parse error");
    return;
  }
  const char *method = jsonObj["method"];
  JsonVariant id = jsonObj["id"];
  if( method == NULL ){
    mcp_sendError(request, id, -32600, "Invalid Request");
    return;
  }
  if( id.isNull() ){
    request->send(202);
    return;
  }

  if( strcmp(method, "tools/call") == 0 && http_isWaitRequest() ){
    const char *name = jsonObj["params"]["name"];
    if( name != NULL && strcmp(name, MCP_TOOL_ECHO_NAME) == 0 ){
      String idJson, argsJson;
      serializeJson(id, idJson);
      JsonVariant args = jsonObj["params"]["arguments"];
      if( args.isNull() )
        argsJson = "{}";
      else
        serializeJson(args, argsJson);
      http_delegateRequest(request, argsJson.c_str(), idJson.c_str());
      return;
    }
  }

  bool known = true;
  AsyncJsonResponse *response = new AsyncJsonResponse(false);
  JsonVariant root = response->getRoot();
  root["jsonrpc"] = "2.0";
  mcp_setId(root, id);

  if( strcmp(method, "initialize") == 0 ){
    JsonObject result = root["result"].to<JsonObject>();
    const char *ver = jsonObj["params"]["protocolVersion"];
    result["protocolVersion"] = (ver != NULL) ? ver : MCP_PROTOCOL_VERSION;
    result["capabilities"].to<JsonObject>()["tools"].to<JsonObject>();
    JsonObject info = result["serverInfo"].to<JsonObject>();
    info["name"] = "esp32-quickjs";
    info["version"] = "1.0.0";
  }else
  if( strcmp(method, "ping") == 0 ){
    root["result"].to<JsonObject>();
  }else
  if( strcmp(method, "tools/list") == 0 ){
    mcp_toolsList(root);
  }else
  if( strcmp(method, "tools/call") == 0 ){
    mcp_toolsCall(root, jsonObj["params"]);
  }else
  {
    known = false;
  }

  if( !known ){
    delete response;
    mcp_sendError(request, id, -32601, "Method not found");
    return;
  }
  response->setLength();
  request->send(response);
}

// Accept に "text/event-stream" を含むリクエスト(MCPクライアントが送る)は、ライブラリ側で
// isHTTP() == false 扱いとなり標準のハンドラに一致しない。そのため isHTTP() を見ない専用ハンドラで受ける。
// Content-Type の完全一致も要求しない。
#define MCP_MAX_BODY_SIZE 16384

class McpHandler : public AsyncWebHandler {
public:
  bool canHandle(AsyncWebServerRequest *request) const override {
    return request->url() == "/mcp" && (HTTP_POST | HTTP_GET | HTTP_DELETE).matches(request->method());
  }

  void handleRequest(AsyncWebServerRequest *request) override {
    if( request->method() != HTTP_POST ){
      AsyncWebServerResponse *response = request->beginResponse(405, "text/plain", "Method Not Allowed");
      response->addHeader("Allow", "POST");
      request->send(response);
      return;
    }
    if( request->_tempObject == NULL ){
      request->send(400, "text/plain", "no body");
      return;
    }
    JsonDocument doc;
    if( deserializeJson(doc, (const char*)request->_tempObject) ){
      request->send(400, "text/plain", "invalid json");
      return;
    }
    JsonVariant json = doc.as<JsonVariant>();
    mcp_handleRequest(request, json);
  }

  void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) override {
    if( total == 0 )
      return;
    if( index == 0 && request->_tempObject == NULL )
      request->_tempObject = calloc(total + 1, sizeof(uint8_t));
    if( request->_tempObject != NULL )
      memcpy((uint8_t*)request->_tempObject + index, data, len);
  }

  bool isRequestHandlerTrivial() const override {
    return false;
  }
};

AsyncWebHandler* mcp_createHandler(void)
{
  return new McpHandler();
}

#endif
