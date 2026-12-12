#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "quickjs.h"
#include "main_config.h"
#include "module_type.h"
#include "module_utils.h"
#include "config_utils.h"
#include <mbedtls/md.h>
#include "quickjs.h"
#include "quickjs_esp32.h"
#include "module_http.h"
#include "mem_utils.h"
#include "endpoint_packet.h"
#ifdef _MCP_ENABLE_
#include "endpoint_mcp.h"
#endif

#define HTTP_RESP_SHIFT   0
#define HTTP_RESP_NONE    0x0
#define HTTP_RESP_TEXT    0x1
#define HTTP_RESP_JSON    0x2
#define HTTP_RESP_BINARY  0x3
#define HTTP_RESP_MASK    0x07

#define HTTP_METHOD_SHIFT          8
#define HTTP_METHOD_GET            0x0
#define HTTP_METHOD_POST_JSON      0x1
#define HTTP_METHOD_POST_URLENCODE 0x2
#define HTTP_METHOD_POST_FORMDATA  0x3
#define HTTP_METHOD_MASK           0x07

#define REALLOC_MIN_SIZE  1024

#define HTTP_RESPONSE_TEXT    0
#define HTTP_RESPONSE_JSON    1
#define HTTP_RESPONSE_BINARY  2

#include <ESPAsyncWebServer.h>
#include <AsyncJson.h>
static JSContext *g_ctx = NULL;
static JSValue g_callback_func = JS_UNDEFINED;

typedef struct{
  char* message;
  char* method;
  AsyncWebServerRequestPtr requestPtr;
  char* mcpId;    // MCP(JSON-RPC)からの要求のときだけ、idをJSON文字列化したもの。通常はNULL
} CUSTOMCALL_EVENT_INFO;
static std::vector<CUSTOMCALL_EVENT_INFO> g_event_list;
#define MAX_CUSTOMCALL_EVENT  4

static long http_sendResponseText(CUSTOMCALL_EVENT_INFO info, const char *message);
static long http_sendResponseError(CUSTOMCALL_EVENT_INFO info, const char *error);

static const char *aws4_request = "aws4_request";
static const char *signedHeaderNamesBase = "host;x-amz-content-sha256;x-amz-date";
static const char *default_region = "ap-northeast-1";

typedef struct _AwsAuthorizationResult {
  char amzDate[16 + 1];
  char payloadHash[32 * 2 + 1];
  char *authorization;
  long result;
} AwsAuthorizationResult;

static AwsAuthorizationResult makeAwsAuthorization(const char *method, const char *host, const char *canonicalUri, const char *canonicalQuerystring,
                            const char *canonicalHeaders, const char *canonicalHeaderNames, const unsigned char *payload, int payload_length, 
                            const char *service, const char *region, const char *accessKeyId, const char *secretAccessKey);

static JSValue aws_bridge(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  String accessKeyId = read_config_string(CONFIG_AWS_CREDENTIAL1);
  String secretAccessKey = read_config_string(CONFIG_AWS_CREDENTIAL2);
  String sessionToken = read_config_string(CONFIG_AWS_CREDENTIAL3);

  JSValue method = JS_GetPropertyStr(ctx, argv[0], "method");
  if( method == JS_UNDEFINED )
    return JS_EXCEPTION;
  const char *method_str = JS_ToCString(ctx, method);
  JS_FreeValue(ctx, method);
  JSValue host = JS_GetPropertyStr(ctx, argv[0], "host");
  if( host == JS_UNDEFINED )
    return JS_EXCEPTION;
  const char *host_str = JS_ToCString(ctx, host);
  JS_FreeValue(ctx, host);
  JSValue canonicalUri = JS_GetPropertyStr(ctx, argv[0], "canonicalUri");
  if( canonicalUri == JS_UNDEFINED )
    return JS_EXCEPTION;
  const char *canonicalUri_str = JS_ToCString(ctx, canonicalUri);
  JS_FreeValue(ctx, canonicalUri);
  JSValue canonicalQuerystring = JS_GetPropertyStr(ctx, argv[0], "canonicalQuerystring");
  const char *canonicalQuerystring_str = NULL;
  if( canonicalQuerystring != JS_UNDEFINED ){
    canonicalQuerystring_str = JS_ToCString(ctx, canonicalQuerystring);
    JS_FreeValue(ctx, canonicalQuerystring);
  }
  JSValue canonicalHeaders = JS_GetPropertyStr(ctx, argv[0], "canonicalHeaders");
  const char *canonicalHeaders_str = NULL;
  if( canonicalHeaders != JS_UNDEFINED ){
    canonicalHeaders_str = JS_ToCString(ctx, canonicalHeaders);
    JS_FreeValue(ctx, canonicalHeaders);
  }
  JSValue canonicalHeaderNames = JS_GetPropertyStr(ctx, argv[0], "canonicalHeaderNames");
  const char *canonicalHeaderNames_str = NULL;
  if( canonicalHeaderNames != JS_UNDEFINED ){
    canonicalHeaderNames_str = JS_ToCString(ctx, canonicalHeaderNames);
    JS_FreeValue(ctx, canonicalHeaderNames);
  }
  JSValue service = JS_GetPropertyStr(ctx, argv[0], "service");
  if( service == JS_UNDEFINED )
    return JS_EXCEPTION;
  const char *service_str = JS_ToCString(ctx, service);
  JS_FreeValue(ctx, service);
  JSValue contentType = JS_GetPropertyStr(ctx, argv[0], "contentType");
  const char *contentType_str = NULL;
  if( contentType != JS_UNDEFINED ){
    contentType_str = JS_ToCString(ctx, contentType);
    JS_FreeValue(ctx, contentType);
  }
  JSValue region = JS_GetPropertyStr(ctx, argv[0], "region");
  const char *region_str = default_region;
  if( region != JS_UNDEFINED ){
    region_str = JS_ToCString(ctx, region);
    JS_FreeValue(ctx, region);
  }

  JSValue payload = JS_GetPropertyStr(ctx, argv[0], "payload");
  const char *payload_str = NULL;
  if( payload != JS_UNDEFINED ){
    payload_str = JS_ToCString(ctx, payload);
    JS_FreeValue(ctx, payload);
  }

  AwsAuthorizationResult amzResult = makeAwsAuthorization(method_str, host_str, canonicalUri_str, canonicalQuerystring_str, canonicalHeaders_str, canonicalHeaderNames_str, (uint8_t*)payload_str, strlen(payload_str), service_str, region_str, accessKeyId.c_str(), secretAccessKey.c_str());
  if( region_str != default_region )
    JS_FreeCString(ctx, region_str);
  JS_FreeCString(ctx, service_str);
  if( amzResult.result != 0 ){
    JS_FreeCString(ctx, canonicalUri_str);
    if( canonicalQuerystring_str != NULL )
      JS_FreeCString(ctx, canonicalQuerystring_str);
    JS_FreeCString(ctx, host_str);
    if( canonicalHeaders_str != NULL )
      JS_FreeCString(ctx, canonicalHeaders_str);
    if( payload_str != NULL )
      JS_FreeCString(ctx, payload_str);
    if( contentType_str != NULL )
      JS_FreeCString(ctx, contentType_str);

    return JS_EXCEPTION;
  }

  JSValue obj = JS_NewObject(ctx);
  JS_SetPropertyStr(ctx, obj, "method", JS_NewString(ctx, method_str));
  JS_FreeCString(ctx, method_str);
  JS_SetPropertyStr(ctx, obj, "canonicalUri", JS_NewString(ctx, canonicalUri_str));
  JS_FreeCString(ctx, canonicalUri_str);
  if( canonicalQuerystring_str != NULL ){
    JS_SetPropertyStr(ctx, obj, "canonicalQuerystring", JS_NewString(ctx, canonicalQuerystring_str));
    JS_FreeCString(ctx, canonicalQuerystring_str);
  }
  JS_SetPropertyStr(ctx, obj, "host", JS_NewString(ctx, host_str));
  String headers = String("host:") + host_str + "\nx-amz-content-sha256:" + amzResult.payloadHash + "\nx-amz-date:" + amzResult.amzDate + "\n";
  JS_FreeCString(ctx, host_str);
  if( canonicalHeaders_str != NULL ){
    headers += canonicalHeaders_str;
    JS_FreeCString(ctx, canonicalHeaders_str);
  }
  if( sessionToken != NULL && sessionToken.length() > 0 )
    headers += String("x-amz-security-token:") + sessionToken + "\n";
  headers += String("authorization:") + amzResult.authorization + "\n";

  utils_mem_free(amzResult.authorization);
  JS_SetPropertyStr(ctx, obj, "headers", JS_NewString(ctx, headers.c_str()));
  if( payload_str != NULL ){
    JS_SetPropertyStr(ctx, obj, "payload", JS_NewString(ctx, payload_str));
    JS_FreeCString(ctx, payload_str);
  }
  if( contentType_str != NULL ){
    JS_SetPropertyStr(ctx, obj, "content_type", JS_NewString(ctx, contentType_str));
    JS_FreeCString(ctx, contentType_str);
  }

  JSValue json = JS_JSONStringify(ctx, obj, JS_UNDEFINED, JS_UNDEFINED);
  JS_FreeValue(ctx, obj);
  if( json == JS_UNDEFINED )
    return JS_EXCEPTION;
  const char *body = JS_ToCString(ctx, json);
  JS_FreeValue(ctx, json);
  if (body == NULL)
    return JS_EXCEPTION;

  String server = read_config_string(CONFIG_FNAME_BRIDGE);

  bool sem = xSemaphoreTake(binSem, portMAX_DELAY);
  HTTPClient http;
  http.begin(server + "/aws"); //HTTP
  http.addHeader("Content-Type", "application/json");

  // HTTP POST JSON
  int status_code = http.POST(body);
  JS_FreeCString(ctx, body);

  JSValue value = JS_EXCEPTION;
  if (status_code != 200){
    Serial.printf("status_code=%d\n", status_code);
  }else{
    String result = http.getString();
    value = JS_NewString(ctx, result.c_str());
  }

end:
  http.end();
  if( sem )
    xSemaphoreGive(binSem);
  return value;
}

static JSValue http_setAwsCredential(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  const char *accessKeyId = JS_ToCString(ctx, argv[0]);
  if( accessKeyId == NULL )
    return JS_EXCEPTION;
  const char *secretAccessKey = JS_ToCString(ctx, argv[1]);
  if( secretAccessKey == NULL )
    return JS_EXCEPTION;
  const char *sessionToken = NULL;
  if( argc > 2 ){
    sessionToken = JS_ToCString(ctx, argv[2]);
    if( sessionToken != NULL && strlen(sessionToken) == 0 ){
      JS_FreeCString(ctx, sessionToken);
      sessionToken = NULL;
    }
  }

  long ret;  
  ret = write_config_string(CONFIG_AWS_CREDENTIAL1, accessKeyId);
  JS_FreeCString(ctx, accessKeyId);
  if( ret != 0 )
    return JS_EXCEPTION;
  ret = write_config_string(CONFIG_AWS_CREDENTIAL2, secretAccessKey);
  JS_FreeCString(ctx, secretAccessKey);
  if( ret != 0 )
    return JS_EXCEPTION;
  if( sessionToken == NULL ){
    ret = write_config_string(CONFIG_AWS_CREDENTIAL3, "");
  }else{
    ret = write_config_string(CONFIG_AWS_CREDENTIAL3, sessionToken);
    JS_FreeCString(ctx, sessionToken);
  }
  if( ret != 0 )
    return JS_EXCEPTION;

  return JS_UNDEFINED;
}

static JSValue http_bridge(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv, int magic)
{
  uint16_t method = (magic >> HTTP_METHOD_SHIFT) & HTTP_METHOD_MASK;
  const char *p_target_type;
  switch(method){
    case HTTP_METHOD_GET: p_target_type = "get"; break;
    case HTTP_METHOD_POST_JSON: p_target_type = "post_json"; break;
    case HTTP_METHOD_POST_FORMDATA: p_target_type = "post_form-data"; break;
    case HTTP_METHOD_POST_URLENCODE: p_target_type = "post_x-www-form-urlencoded"; break;
    default: {
      return JS_EXCEPTION;
    }
  }

  const char *target_host = JS_ToCString(ctx, argv[0]);
  if( target_host == NULL )
    return JS_EXCEPTION;

  JSValue obj = JS_NewObject(ctx);
  if (argc >= 1)
    JS_SetPropertyStr(ctx, obj, "qs", JS_DupValue(ctx, argv[1]));
  if (argc >= 2){
    if( method == HTTP_METHOD_POST_JSON)
      JS_SetPropertyStr(ctx, obj, "body", JS_DupValue(ctx, argv[2]));
    else if( method != HTTP_METHOD_GET)
      JS_SetPropertyStr(ctx, obj, "params", JS_DupValue(ctx, argv[2]));
  }
  if (argc >= 3)
    JS_SetPropertyStr(ctx, obj, "headers", JS_DupValue(ctx, argv[3]));

  JSValue json = JS_JSONStringify(ctx, obj, JS_UNDEFINED, JS_UNDEFINED);
  JS_FreeValue(ctx, obj);
  if( json == JS_UNDEFINED || json == JS_EXCEPTION ){
    JS_FreeCString(ctx, target_host);
    return JS_EXCEPTION;
  }
  const char *body = JS_ToCString(ctx, json);
  if (body == NULL){
    JS_FreeCString(ctx, target_host);
    JS_FreeValue(ctx, json);
    return JS_EXCEPTION;
  }

  String server = read_config_string(CONFIG_FNAME_BRIDGE);

  // Serial.printf("target_host=%s\n", target_host);
  // Serial.printf("target_type=%s\n", p_target_type);
  // Serial.printf("server=%s\n", server.c_str());
  // Serial.printf("body=%s\n", body);

  bool sem = xSemaphoreTake(binSem, portMAX_DELAY);
  HTTPClient http;
  http.begin(server + "/agent"); //HTTP
  http.addHeader("Content-Type", "application/json");
  http.addHeader("target_host", target_host);
  http.addHeader("target_type", p_target_type);
  JS_FreeCString(ctx, target_host);

  // HTTP POST JSON
  int status_code = http.POST(body);
  JS_FreeCString(ctx, body);
  JS_FreeValue(ctx, json);

  uint8_t response_type = ( magic >> HTTP_RESP_SHIFT ) & HTTP_RESP_MASK;
  JSValue value = JS_EXCEPTION;
  if ( status_code < 200 || 300 <= status_code ){
    Serial.printf("status_code=%d\n", status_code);
    goto end;
  }

  if (response_type == HTTP_RESP_JSON ){
    String result = http.getString();
    value = JS_ParseJSON(ctx, result.c_str(), strlen(result.c_str()), "json");
  }else if( response_type == HTTP_RESP_TEXT ){
    String result = http.getString();
    const char *buffer = result.c_str();
    value = JS_NewString(ctx, buffer);
  }else if( response_type == HTTP_RESP_BINARY ){
    uint32_t alloclen = REALLOC_MIN_SIZE;
    unsigned char *bin;
    unsigned long index = 0;
    WiFiClient *stream = http.getStreamPtr();
    int responseLen = http.getSize();
    if( responseLen >= 0){
      bin = (unsigned char*)utils_mem_alloc(responseLen);
      if( bin == NULL )
        goto end;

      while (index < responseLen) {
          size_t available = stream->available();
          if (available > 0) {
              size_t toRead = min(available, (size_t)1024);
              int readed = stream->readBytes(&bin[index], toRead);
              index += readed;
          } else {
              delay(1);
          }
      }
    }else{
      bin = (unsigned char*)utils_mem_realloc(NULL, alloclen);
      if( bin == NULL )
        goto end;

      unsigned long last = millis();
      while (http.connected() && (millis() - last < 100)) {
          size_t size = stream->available();
          if (size > 0) {
            last = millis();
            if( (index + size ) > alloclen ){
              alloclen += ((index + size) > (alloclen + REALLOC_MIN_SIZE)) ? size : REALLOC_MIN_SIZE;
              unsigned char *t = (unsigned char*)utils_mem_realloc(bin, alloclen);
              if( t == NULL ){
                utils_mem_free(bin);
                goto end;
              }
              bin = t;
            }
            int clen = stream->readBytes(&bin[index], size);
            index += clen;
          }else{
            delay(1);
          }
      }
    }
//    value = create_Uint8Array(ctx, bin, index);
//    value = JS_NewArrayBufferCopy(ctx, bin, index);
    value = JS_NewArrayBuffer(ctx, bin, index, my_mem_free, NULL, false);
//    free(bin);
  }else if( response_type == HTTP_RESP_NONE ){
    value = JS_UNDEFINED;
  }

end:
  http.end();
  if( sem )
    xSemaphoreGive(binSem);

  return value;
}

// 0: "", 1: string, -1: undefined, -2: unknown
static String getStringValue(JSContext *ctx, JSValueConst value, const char *key, long *len)
{
  JSValue param = JS_GetPropertyStr(ctx, value, key);
  if( param == JS_UNDEFINED){
    *len = -1;
    return String("");
  }
  const char *str = JS_ToCString(ctx, param);
  JS_FreeValue(ctx, param);
  if( str == NULL ){
    *len = -2;
    return String("");
  }
  String strValue = String(str);
  *len = strlen(str);
  JS_FreeCString(ctx, str);

  return strValue;
}

// 0: int32_t, -1: undefined
static int32_t getNumberValue(JSContext *ctx, JSValueConst value, const char *key, long *result)
{
  JSValue param = JS_GetPropertyStr(ctx, value, key);
  if( param == JS_UNDEFINED){
    *result = -1;
    return 0;
  }
  int32_t numberValue;
  JS_ToInt32(ctx, &numberValue, param);
  *result = 0;
  JS_FreeValue(ctx, param);

  return numberValue;
}

static JSValue http_request(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  JSValue returnValue = JS_EXCEPTION;
  long len;
  String url = getStringValue(ctx, argv[0], "url", &len);
  if( len <= 0 )
    return JS_EXCEPTION;

  String method = getStringValue(ctx, argv[0], "method", &len);
  if( len <= 0 )
    method = "GET";
  method.toUpperCase();

  String content_type = getStringValue(ctx, argv[0], "content_type", &len);

  int8_t type_response_type;
  long ret;
  int32_t response_type = getNumberValue(ctx, argv[0], "response_type", &ret);
  if( ret < 0 )
    response_type = HTTP_RESPONSE_TEXT;

  JSValue body = JS_GetPropertyStr(ctx, argv[0], "body");
  JSValue qs = JS_GetPropertyStr(ctx, argv[0], "qs");
  JSValue headers = JS_GetPropertyStr(ctx, argv[0], "headers");

  HTTPClient http;
  int status_code = 0;

  if( qs != JS_UNDEFINED ){
    JSPropertyEnum *atoms;
    uint32_t len;
    int ret = JS_GetOwnPropertyNames(ctx, &atoms, &len, qs, JS_GPN_ENUM_ONLY | JS_GPN_STRING_MASK);
    if (ret != 0)
      goto end;
    bool first = true;
    for (int i = 0; i < len; i++){
      JSAtom atom = atoms[i].atom;
      const char *name = JS_AtomToCString(ctx, atom);
      if( name != NULL ){
        JSValue value = JS_GetPropertyStr(ctx, qs, name);
        JS_FreeCString(ctx, name);
        const char *str = JS_ToCString(ctx, value);
        if( str != NULL ){
//            Serial.printf("%s=%s\n", name, str);
          if( first ){
            if (url.indexOf('?') >= 0)
              url += "&";
            else
              url += "?";
            first = false;
          }else{
            url += "&";
          }
          url += name;
          url += "=";
          url += urlencode(str);
          JS_FreeCString(ctx, str);
        }
      }
      JS_FreeAtom(ctx, atom);
    }
  }

  http.begin(url);
  if( !method.equals("GET") && content_type.length() > 0 )
    http.addHeader("Content-Type", content_type);
  
  if( headers != JS_UNDEFINED && JS_IsObject(headers) ){
    JSPropertyEnum *atoms;
    uint32_t len;
    int ret = JS_GetOwnPropertyNames(ctx, &atoms, &len, headers, JS_GPN_ENUM_ONLY | JS_GPN_STRING_MASK);
    if (ret != 0)
      goto end;
    for (int i = 0; i < len; i++){
      JSAtom atom = atoms[i].atom;
      const char *name = JS_AtomToCString(ctx, atom);
      if( name != NULL ){
        JSValue value = JS_GetPropertyStr(ctx, headers, name);
        JS_FreeCString(ctx, name);
        const char *str = JS_ToCString(ctx, value);
        JS_FreeValue(ctx, value);
        if( str != NULL ){
//          Serial.printf("%s=%s\n", name, str);
          http.addHeader(name, str);
          JS_FreeCString(ctx, str);
        }
      }
      JS_FreeAtom(ctx, atom);
    }
  }

  // Serial.println("url=" + url);
  // Serial.println("method=" + method);
  // Serial.println("content_type=" + content_type);
  if( body != JS_UNDEFINED ){
    if( JS_IsObject(body) ){
      uint8_t *p_buffer;
      uint8_t unit_size;
      uint32_t unit_num;
      JSValue vbuffer = getBinaryFromTypedArray(ctx, body, (void**)&p_buffer, &unit_size, &unit_num);
      if( vbuffer != JS_NULL ){
        if( unit_size != 1 ){
          JS_FreeValue(ctx, vbuffer);
          goto end;
        }
        status_code = http.sendRequest(method.c_str(), p_buffer, unit_num);
        JS_FreeValue(ctx, vbuffer);
      }else{
        String body_str = String("");
        if( content_type.equals("application/www-form-urlencoded")){
          JSPropertyEnum *atoms;
          uint32_t len;
          int ret = JS_GetOwnPropertyNames(ctx, &atoms, &len, body, JS_GPN_ENUM_ONLY | JS_GPN_STRING_MASK);
          if (ret != 0)
            goto end;

          bool first = true;
          for (int i = 0; i < len; i++){
            JSAtom atom = atoms[i].atom;
            const char *name = JS_AtomToCString(ctx, atom);
            if( name != NULL ){
              JSValue value = JS_GetPropertyStr(ctx, body, name);
              JS_FreeCString(ctx, name);
              const char *str = JS_ToCString(ctx, value);
              JS_FreeValue(ctx, value);
              if( str != NULL ){
  //              Serial.printf("%s=%s\n", name, str);
                if( first ){
                  first = false;
                }else{
                  body_str += "&";
                }
                body_str += name;
                body_str += "=";
                body_str += urlencode(str);
                JS_FreeCString(ctx, str);
              }
            }
            JS_FreeAtom(ctx, atom);
          }
          status_code = http.sendRequest(method.c_str(), body_str);
        }else{
          JSValue json = JS_JSONStringify(ctx, body, JS_UNDEFINED, JS_UNDEFINED);
          if( json == JS_UNDEFINED )
            goto end;
          const char *p_body = JS_ToCString(ctx, json);
  //        Serial.printf("body=%s\n", p_body);
          JS_FreeValue(ctx, json);
          if( p_body == NULL )
            goto end;
          status_code = http.sendRequest(method.c_str(), (uint8_t*)p_body, strlen(p_body));
          JS_FreeCString(ctx, p_body);
        }
      }
    }else if( JS_IsString(body) ){
      const char *p_body = JS_ToCString(ctx, body);
//      Serial.printf("body=%s\n", p_body);
      status_code = http.sendRequest(method.c_str(), p_body);
      JS_FreeCString(ctx, p_body);
    }else{
      goto end;
    }
  }else{
    if( content_type.equals("application/json"))
      status_code = http.sendRequest(method.c_str(), "{}");
    else
      status_code = http.sendRequest(method.c_str());
  }

  if( body != JS_UNDEFINED ){
    JS_FreeValue(ctx, body);
    body = JS_UNDEFINED;
  }
  if( qs != JS_UNDEFINED ){
    JS_FreeValue(ctx, qs);
    qs = JS_UNDEFINED;
  }
  if( headers != JS_UNDEFINED ){
    JS_FreeValue(ctx, headers);
    headers = JS_UNDEFINED;
  }
    
  if (200 <= status_code && status_code < 300){
    if( response_type == HTTP_RESPONSE_TEXT ){
      String result = http.getString();
      const char *buffer = result.c_str();
      returnValue = JS_NewString(ctx, buffer);
    }else if( response_type == HTTP_RESPONSE_JSON ){
      String result = http.getString();
      const char *buffer = result.c_str();
      returnValue = JS_ParseJSON(ctx, buffer, strlen(buffer), "json");
    }else if( response_type == HTTP_RESPONSE_BINARY){
      uint32_t alloclen = REALLOC_MIN_SIZE;
      unsigned char *bin;
      unsigned long index = 0;
      WiFiClient *stream = http.getStreamPtr();
      int responseLen = http.getSize();
  //    Serial.printf("responseLen=%d freeheep=%d\n", responseLen, ESP.getFreeHeap());
      if( responseLen >= 0){
        bin = (unsigned char*)utils_mem_alloc(responseLen);
        if( bin == NULL )
          goto end;

        while (index < responseLen) {
            size_t available = stream->available();
            if (available > 0) {
                size_t toRead = min(available, (size_t)1024);
                int readed = stream->readBytes(&bin[index], toRead);
                index += readed;
            } else {
                delay(1);
            }
        }
      }else{
        bin = (unsigned char*)utils_mem_realloc(NULL, alloclen);
        if( bin == NULL )
          goto end;

        unsigned long last = millis();
        while (http.connected() && (millis() - last < 100)) {
            size_t size = stream->available();
            if (size > 0) {
              last = millis();
              if( (index + size ) > alloclen ){
                alloclen += ((index + size) > (alloclen + REALLOC_MIN_SIZE)) ? size : REALLOC_MIN_SIZE;
                unsigned char *t = (unsigned char*)utils_mem_realloc(bin, alloclen);
                if( t == NULL ){
                  utils_mem_free(bin);
                  goto end;
                }
                bin = t;
              }
              int clen = stream->readBytes(&bin[index], size);
              index += clen;
            }else{
              delay(1);
            }
        }
      }
      returnValue = JS_NewArrayBuffer(ctx, bin, index, my_mem_free, NULL, false);
    }
  }else{
    Serial.printf("status_code=%d\n", status_code);
    goto end;
  }

end:
  http.end();

  if( body != JS_EXCEPTION )
    JS_FreeValue(ctx, body);
  if( qs != JS_EXCEPTION )
    JS_FreeValue(ctx, qs);
  if( headers != JS_EXCEPTION )
    JS_FreeValue(ctx, headers);
  
  return returnValue;
}

static JSValue http_setCustomCallback(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  if( g_callback_func != JS_UNDEFINED )
    JS_FreeValue(g_ctx, g_callback_func);

  g_ctx = ctx;
  g_callback_func = JS_DupValue(ctx, argv[0]);

  return JS_UNDEFINED;
}

static JSValue http_pushMessage(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  const char *host = JS_ToCString(ctx, argv[0]);
  if( host == NULL )
    return JS_EXCEPTION;

  String url("http://");
  url += host;
  url += "/customcall_post";
  JS_FreeCString(ctx, host);

  JSValue obj = JS_NewObject(ctx);
  if( obj == JS_UNDEFINED )
    return JS_EXCEPTION;
  JS_SetPropertyStr(ctx, obj, "message", JS_DupValue(ctx, argv[1]));
  JSValue json = JS_JSONStringify(ctx, obj, JS_UNDEFINED, JS_UNDEFINED);
  if( json == JS_UNDEFINED ){
    JS_FreeValue(ctx, obj);
    return JS_EXCEPTION;
  }
  JS_FreeValue(ctx, obj);
  const char *body = JS_ToCString(ctx, json);
  if( body == NULL ){
    JS_FreeValue(ctx, json);
    return JS_EXCEPTION;
  }
  HTTPClient http;
  http.begin(url); //HTTP
  http.addHeader("Content-Type", "application/json");

  // HTTP POST JSON
  int status_code = http.POST(body);
  JS_FreeCString(ctx, body);
  JS_FreeValue(ctx, json);
  if (status_code != 200){
    Serial.printf("status_code=%d\n", status_code);
    return JS_EXCEPTION;
  }

  String response = http.getString();
  JSValue value = JS_ParseJSON(ctx, response.c_str(), strlen(response.c_str()), "json");
  if( value == JS_UNDEFINED || value == JS_EXCEPTION )
    return JS_EXCEPTION;
  JSValue status = JS_GetPropertyStr(ctx, value, "status");
  if( status == JS_UNDEFINED ){
    JS_FreeValue(ctx, value);
    return JS_EXCEPTION;
  }
  const char *status_str = JS_ToCString(ctx, status);
  if( strcmp(status_str, "OK") != 0 ){
    JS_FreeCString(ctx, status_str);
    JS_FreeValue(ctx, status);
    JS_FreeValue(ctx, value);
    return JS_EXCEPTION;
  }

  JSValue result = JS_GetPropertyStr(ctx, value, "message");
  JS_FreeValue(ctx, value);

  return result;
}

static JSValue http_setHttpContent(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  const char *content_type = JS_ToCString(ctx, argv[0]);
  if( content_type == NULL )
    return JS_EXCEPTION;

  if(JS_IsString(argv[1])){
    const char *content = JS_ToCString(ctx, argv[1]);
    if( content == NULL ){
      JS_FreeCString(ctx, content_type);
      return JS_EXCEPTION;
    }
    long ret = packet_set_content((const uint8_t*)content, strlen(content), content_type);
    JS_FreeCString(ctx, content);
    if( ret != 0 ){
      JS_FreeCString(ctx, content_type);
      return JS_EXCEPTION;
    }
  }else{
    uint8_t *p_buffer;
    uint32_t len;
    JSValue vbuffer = from_Uint8Array(ctx, argv[1], &p_buffer, &len);
    if (JS_IsNull(vbuffer)){
      JS_FreeCString(ctx, content_type);
      return JS_EXCEPTION;
    }
    long ret = packet_set_content(p_buffer, (size_t)len, content_type);
    JS_FreeValue(ctx, vbuffer);
    if( ret != 0 ){
      JS_FreeCString(ctx, content_type);
      return JS_EXCEPTION;
    }
  }
  JS_FreeCString(ctx, content_type);

  return JS_UNDEFINED;
}


static JSValue http_clearHttpContent(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  packet_clear_content();
  return JS_UNDEFINED;
}

static JSValue http_fetch(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  if( argc < 2 )
    return JS_EXCEPTION;

  int32_t type;
  JS_ToInt32(ctx, &type, argv[0]);

  return http_bridge(ctx, jsThis, argc - 1, &argv[1], type);
}

static JSValue http_setHttpBridgeServer(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  const char *url = JS_ToCString(ctx, argv[0]);
  if( url == NULL )
    return JS_EXCEPTION;

  long ret;  
  ret = write_config_string(CONFIG_FNAME_BRIDGE, url);
  JS_FreeCString(ctx, url);
  if( ret != 0 )
    return JS_EXCEPTION;

  return JS_UNDEFINED;
}

static JSValue http_getHttpBridgeServer(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  String url = read_config_string(CONFIG_FNAME_BRIDGE);

  return JS_NewString(ctx, url.c_str());
}

#ifdef _MCP_ENABLE_
static JSValue http_setMcpCallSchema(JSContext *ctx, JSValueConst jsThis, int argc, JSValueConst *argv)
{
  if( argc < 1 )
    return JS_EXCEPTION;

  const char *schema = JS_ToCString(ctx, argv[0]);
  if( schema == NULL )
    return JS_EXCEPTION;

  long ret = set_mcp_call_schema(schema);
  JS_FreeCString(ctx, schema);
  if( ret != 0 )
    return JS_EXCEPTION;

  return JS_UNDEFINED;
}
#endif

static const JSCFunctionListEntry http_funcs[] = {
    JSCFunctionListEntry{"fetchAws", 0, JS_DEF_CFUNC, 0, {
                           func : {1, JS_CFUNC_generic, aws_bridge}
                         }},
    JSCFunctionListEntry{"setAwsCredential", 0, JS_DEF_CFUNC, 0, {
                           func : {3, JS_CFUNC_generic, http_setAwsCredential}
                         }},
    JSCFunctionListEntry{"setHttpContent", 0, JS_DEF_CFUNC, 0, {
                           func : {1, JS_CFUNC_generic, http_setHttpContent}
                         }},
    JSCFunctionListEntry{"clearHttpContent", 0, JS_DEF_CFUNC, 0, {
                           func : {1, JS_CFUNC_generic, http_clearHttpContent}
                         }},
    JSCFunctionListEntry{"request", 0, JS_DEF_CFUNC, 0, {
                           func : {1, JS_CFUNC_generic, http_request}
                         }},
    JSCFunctionListEntry{"fetch", 0, JS_DEF_CFUNC, 0, {
                           func : {5, JS_CFUNC_generic, http_fetch}
                         }},
    JSCFunctionListEntry{"setHttpBridgeServer", 0, JS_DEF_CFUNC, 0, {
                           func : {1, JS_CFUNC_generic, http_setHttpBridgeServer}
                         }},
    JSCFunctionListEntry{"getHttpBridgeServer", 0, JS_DEF_CFUNC, 0, {
                           func : {0, JS_CFUNC_generic, http_getHttpBridgeServer}
                         }},
    JSCFunctionListEntry{"setCustomCallback", 0, JS_DEF_CFUNC, 0, {
                          func : {1, JS_CFUNC_generic, http_setCustomCallback}
                        }},
    JSCFunctionListEntry{"pushMessage", 0, JS_DEF_CFUNC, 0, {
                          func : {2, JS_CFUNC_generic, http_pushMessage}
                        }},
#ifdef _MCP_ENABLE_
    JSCFunctionListEntry{"setMcpCallSchema", 0, JS_DEF_CFUNC, 0, {
                          func : {1, JS_CFUNC_generic, http_setMcpCallSchema}
                        }},
#endif
    JSCFunctionListEntry{
        "resp_none", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_RESP_NONE << HTTP_RESP_SHIFT)
        }},
    JSCFunctionListEntry{
        "resp_text", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_RESP_TEXT << HTTP_RESP_SHIFT)
        }},
    JSCFunctionListEntry{
        "resp_json", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_RESP_JSON << HTTP_RESP_SHIFT)
        }},
    JSCFunctionListEntry{
        "resp_binary", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_RESP_BINARY << HTTP_RESP_SHIFT)
        }},
    JSCFunctionListEntry{
        "method_get", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_METHOD_GET << HTTP_METHOD_SHIFT)
        }},
    JSCFunctionListEntry{
        "method_post_json", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_METHOD_POST_JSON << HTTP_METHOD_SHIFT)
        }},
    JSCFunctionListEntry{
        "method_post_urlencode", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_METHOD_POST_URLENCODE << HTTP_METHOD_SHIFT)
        }},
    JSCFunctionListEntry{
        "method_post_formdata", 0, JS_DEF_PROP_INT32, 0, {
          i32 : (HTTP_METHOD_POST_FORMDATA << HTTP_METHOD_SHIFT)
        }},
    JSCFunctionListEntry{
        "HTTP_RESP_TEXT", 0, JS_DEF_PROP_INT32, 0, {
          i32 : HTTP_RESPONSE_TEXT
        }},
    JSCFunctionListEntry{
        "HTTP_RESP_JSON", 0, JS_DEF_PROP_INT32, 0, {
          i32 : HTTP_RESPONSE_JSON
        }},
    JSCFunctionListEntry{
        "HTTP_RESP_BINARY", 0, JS_DEF_PROP_INT32, 0, {
          i32 : HTTP_RESPONSE_BINARY
        }},
};

JSModuleDef *addModule_http(JSContext *ctx, JSValue global)
{
  JSModuleDef *mod;
  mod = JS_NewCModule(ctx, "Http", [](JSContext *ctx, JSModuleDef *m)
                      { return JS_SetModuleExportList(
                            ctx, m, http_funcs,
                            sizeof(http_funcs) / sizeof(JSCFunctionListEntry)); });
  if (mod){
    JS_AddModuleExportList(
        ctx, mod, http_funcs,
        sizeof(http_funcs) / sizeof(JSCFunctionListEntry));
  }

  return mod;
}

void loopModule_http(void)
{
  if( http_isWaitRequest() ){
    while(g_event_list.size() > 0){
      CUSTOMCALL_EVENT_INFO info = (CUSTOMCALL_EVENT_INFO)g_event_list.front();

      JSValue objs[2];
      objs[0] = (info.message != NULL ) ? JS_NewString(g_ctx, info.message) : JS_UNDEFINED;
      objs[1] = JS_NewString(g_ctx, info.method);

      ESP32QuickJS *qjs = (ESP32QuickJS *)JS_GetContextOpaque(g_ctx);
      JSValue ret = qjs->callJsFunc_with_arg(g_ctx, g_callback_func, g_callback_func, 2, objs);

      if( objs[0] != JS_UNDEFINED )
        JS_FreeValue(g_ctx, objs[0]);
      JS_FreeValue(g_ctx, objs[1]);
      if (!JS_IsException(ret)) {
        if( ret != JS_UNDEFINED ){
          const char *message = JS_ToCString(g_ctx, ret);
          http_sendResponseText(info, message);
          JS_FreeCString(g_ctx, message);
        }else{
          http_sendResponseText(info, NULL);
        }
      }else{
        http_sendResponseError(info,"unknown");
      }
      JS_FreeValue(g_ctx, ret);
      g_event_list.erase(g_event_list.begin());
    }
  }
}

void endModule_http(void)
{
  if( g_callback_func != JS_UNDEFINED ){
    JS_FreeValue(g_ctx, g_callback_func);
    g_callback_func = JS_UNDEFINED;
  }

  while(g_event_list.size() > 0){
    CUSTOMCALL_EVENT_INFO info = (CUSTOMCALL_EVENT_INFO)g_event_list.front();
    http_sendResponseError(info, "script stopped");
    g_event_list.erase(g_event_list.begin());
  }
  g_ctx = NULL;
  packet_clear_content();
#ifdef _MCP_ENABLE_
  clear_mcp_call_schema();
#endif
}

JsModuleEntry http_module = {
  "Http",
  NULL,
  addModule_http,
  loopModule_http,
  endModule_http
};

long http_delegateRequest(AsyncWebServerRequest *request, const char *message, const char *mcpId)
{
  if( g_event_list.size() >= MAX_CUSTOMCALL_EVENT ){
      CUSTOMCALL_EVENT_INFO info = g_event_list.front();
      http_sendResponseError(info, "too many requests");
      g_event_list.erase(g_event_list.begin());
  }

  CUSTOMCALL_EVENT_INFO info;  
  info.message = (message != NULL) ? strdup(message) : NULL;
  info.mcpId = (mcpId != NULL) ? strdup(mcpId) : NULL;
  const char *method = (mcpId != NULL) ? "MCP" : request->methodToString();
  info.method = strdup(method);

  info.requestPtr = request->pause();

  g_event_list.push_back(info);

  return 0;
}

bool http_isWaitRequest(void)
{
  return ( g_callback_func != JS_UNDEFINED );
}

static AsyncJsonResponse* makeResponse(const char *status, const char *message, const char *endpoint){
  AsyncJsonResponse *response = new AsyncJsonResponse(false);
  const JsonObject& responseResult = response->getRoot();
  responseResult["status"] = status;
  if( endpoint != NULL )
    responseResult["endpoint"] = (char*)endpoint;
  if( message != NULL )
    responseResult["message"] = (char*)message;
  response->setLength();
  return response;
}

#ifdef _MCP_ENABLE_
static AsyncJsonResponse* makeMcpResponse(const char *idJson, const char *text, bool isError){
  AsyncJsonResponse *response = new AsyncJsonResponse(false);
  JsonVariant root = response->getRoot();
  root["jsonrpc"] = "2.0";
  JsonDocument idDoc;
  if( deserializeJson(idDoc, idJson) == DeserializationError::Ok )
    root["id"] = idDoc.as<JsonVariant>();
  else
    root["id"] = (char*)NULL;
  JsonObject result = root["result"].to<JsonObject>();
  JsonObject content = result["content"].to<JsonArray>().add<JsonObject>();
  content["type"] = "text";
  content["text"] = String((text != NULL) ? text : "");
  result["isError"] = isError;
  response->setLength();
  return response;
}
#endif

static long http_sendResponse(CUSTOMCALL_EVENT_INFO info, bool ok, const char *message)
{
  if( info.method != NULL)
    free(info.method);

  long ret = -1;
  if (auto request = info.requestPtr.lock()) {
#ifdef _MCP_ENABLE_
    AsyncJsonResponse *response = (info.mcpId != NULL)
      ? makeMcpResponse(info.mcpId, message, !ok)
      : makeResponse(ok ? "OK" : "NG", message, "/customcall");
#else
    AsyncJsonResponse *response = makeResponse(ok ? "OK" : "NG", message, "/customcall");
#endif
    request->send(response);
    info.requestPtr.reset();
    ret = 0;
  }else{
    Serial.printf("http_sendResponse: request expired (mcp=%d)\n", info.mcpId != NULL);
  }

  if( info.message != NULL)
    free(info.message);
  if( info.mcpId != NULL)
    free(info.mcpId);
    
  return ret;
}

static long http_sendResponseText(CUSTOMCALL_EVENT_INFO info, const char *message)
{
  return http_sendResponse(info, true, message);
}

static long http_sendResponseError(CUSTOMCALL_EVENT_INFO info, const char *error)
{
  return http_sendResponse(info, false, error);
}

static long hmacCreate(const uint8_t *p_key, int key_len, const uint8_t *p_input, int input_len, uint8_t *p_result)
{
  mbedtls_md_context_t context;
  
  mbedtls_md_init(&context);
  mbedtls_md_setup(&context, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_md_hmac_starts(&context, p_key, key_len);
  if( p_input != NULL )
    mbedtls_md_hmac_update(&context, p_input, input_len);
  mbedtls_md_hmac_finish(&context, p_result); // 32 bytes
  mbedtls_md_free(&context);

  return 0;
}

static long hashCreate(const uint8_t *p_input, int length, uint8_t *p_result)
{  
  mbedtls_md_context_t context;

  mbedtls_md_init(&context);
  mbedtls_md_setup(&context, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  if( p_input != NULL )
    mbedtls_md_update(&context, (const unsigned char*)p_input, length);
  mbedtls_md_finish(&context, p_result); // 32 bytes

  return 0;
}

static char tohex(int i){
  if( i < 10 )
    return '0' + i;
  else if( i < 16 )
    return 'a' + (i - 10);
  else
    return '0';
}
static void toHexStr(int len, const uint8_t *p_bin, char *p_hex){
  for( int i = 0 ; i < len ; i++ ){
    p_hex[i * 2] = tohex((p_bin[i] >> 4 ) & 0x0f);
    p_hex[i * 2 + 1] = tohex(p_bin[i] & 0x0f);
  }
  p_hex[len * 2] = '\0';
}

static void getSignatureKey(const char *key, const char *dateStamp, const char *regionName, const char *serviceName, uint8_t *kSigning){
  int key_len = strlen("AWS4") + strlen(key);
  char *temp_key = (char*)utils_mem_alloc(key_len + 1);
  sprintf(temp_key, "%s%s", "AWS4", key);

  uint8_t kDate[32];
  hmacCreate((const uint8_t*)temp_key, strlen(temp_key), (const uint8_t*)dateStamp, strlen(dateStamp), kDate);
  utils_mem_free(temp_key);

  uint8_t kRegion[32];
  hmacCreate(kDate, sizeof(kDate), (const uint8_t*)regionName, strlen(regionName), kRegion);

  uint8_t kService[32];
  hmacCreate(kRegion, sizeof(kRegion), (const uint8_t*)serviceName, strlen(serviceName), kService);

  hmacCreate(kService, sizeof(kService), (const uint8_t*)aws4_request, strlen(aws4_request), kSigning);
}

static AwsAuthorizationResult makeAwsAuthorization(const char *method, const char *host, const char *canonicalUri, const char *canonicalQuerystring,
                            const char *canonicalHeaders,const char *canonicalHeaderNames, const unsigned char *payload, int payload_length, 
                            const char *service, const char *region, const char *accessKeyId, const char *secretAccessKey)
{
  // Serial.printf("method=%s\n", method);
  // Serial.printf("host=%s\n", host);
  // Serial.printf("canonicalUri=%s\n", canonicalUri);
  // if( canonicalQuerystring != NULL )
  //   Serial.printf("canonicalQuerystring=%s\n", canonicalQuerystring);
  // if( canonicalHeaders != NULL )
  //   Serial.printf("canonicalHeaders=%s\n", canonicalHeaders);
  // if( canonicalHeaderNames != NULL )
  //   Serial.printf("canonicalHeaderNames=%s\n", canonicalHeaderNames);
  // Serial.printf("service=%s\n", service);
  // if( payload != NULL )
  //   Serial.printf("payload=%s\n", payload);
  // Serial.printf("region=%s\n", region);
  // Serial.printf("accessKeyId=%s\n", accessKeyId);
  // Serial.printf("secretAccessKey=%s\n", secretAccessKey);
  
  AwsAuthorizationResult amzResult;
  amzResult.result = -1;
  amzResult.authorization = NULL;
  
  time_t now = time(nullptr);
  struct tm* utcTime = gmtime(&now); 
  if( utcTime->tm_year == 70 )
    return amzResult;

  char dateStamp[9] = "19000101";
  sprintf(dateStamp, "%04d%02d%02d", 1900 + utcTime->tm_year, utcTime->tm_mon + 1, utcTime->tm_mday);
  sprintf(amzResult.amzDate, "%04d%02d%02dT%02d%02d%02dZ", 1900 + utcTime->tm_year, utcTime->tm_mon + 1, utcTime->tm_mday, utcTime->tm_hour, utcTime->tm_min, utcTime->tm_sec);

  uint8_t payloadHash[32];
  hashCreate(payload, payload_length, payloadHash);
  toHexStr(sizeof(payloadHash), payloadHash, amzResult.payloadHash);

  String signedHeaderNames = String(signedHeaderNamesBase);
  if( canonicalHeaderNames != NULL && strlen(canonicalHeaderNames) > 0)
    signedHeaderNames += String(";") + canonicalHeaderNames;
  String headers = String("host:") + host + "\n" + "x-amz-content-sha256:" + amzResult.payloadHash + "\n" + "x-amz-date:" + amzResult.amzDate + "\n";
  if( canonicalHeaders != NULL )
     headers += String(canonicalHeaders);

  int canonicalRequest_len = strlen(method) + 1 + strlen(canonicalUri) + 1 + (canonicalQuerystring != NULL ? strlen(canonicalQuerystring) : 0) + 1 + headers.length() + 1 + signedHeaderNames.length() + 1 + strlen(amzResult.payloadHash);
  char *canonicalRequest = (char*)utils_mem_alloc(canonicalRequest_len + 1);
  sprintf(canonicalRequest, "%s\n%s\n%s\n%s\n%s\n%s", method, canonicalUri, (canonicalQuerystring != NULL ? canonicalQuerystring : ""), headers.c_str(), signedHeaderNames.c_str(), amzResult.payloadHash);

  uint8_t hashCanonicalRequest[32];
  hashCreate((uint8_t*)canonicalRequest, strlen(canonicalRequest), hashCanonicalRequest);
  utils_mem_free(canonicalRequest);
  char hashCanonicalRequest_Hex[sizeof(hashCanonicalRequest) * 2 + 1];
  toHexStr(sizeof(hashCanonicalRequest), hashCanonicalRequest, hashCanonicalRequest_Hex);

  int scope_len = strlen(dateStamp) + 1 + strlen(region) + 1 + strlen(service) + 1 + strlen(aws4_request);
  char *credentialScope = (char*)utils_mem_alloc(scope_len + 1);
  sprintf(credentialScope, "%s/%s/%s/%s", dateStamp, region, service, aws4_request);

  const char *algorithm = "AWS4-HMAC-SHA256";
  int stringToSign_len = strlen(algorithm) + 1 + strlen(amzResult.amzDate) + 1 + strlen(credentialScope) + 1 + strlen(hashCanonicalRequest_Hex);
  char *stringToSign = (char*)utils_mem_alloc(stringToSign_len + 1);
  sprintf(stringToSign, "%s\n%s\n%s\n%s", algorithm, amzResult.amzDate, credentialScope, hashCanonicalRequest_Hex);

  uint8_t signingKey[32];
  getSignatureKey(secretAccessKey, dateStamp, region, service, signingKey);
  char signingKey_Hex[sizeof(signingKey) * 2 + 1];
  toHexStr(sizeof(signingKey), signingKey, signingKey_Hex);

  uint8_t signature[32];
  hmacCreate(signingKey, sizeof(signingKey), (const uint8_t*)stringToSign, strlen(stringToSign), signature);
  utils_mem_free(stringToSign);
  char signature_Hex[sizeof(signature) * 2 + 1];
  toHexStr(sizeof(signature), signature, signature_Hex);

  int authorization_len = strlen(algorithm) + strlen(" Credential=") + strlen(accessKeyId) + 1 + strlen(credentialScope) + strlen(", SignedHeaders=") + signedHeaderNames.length() + strlen(", Signature=") + strlen(signature_Hex);
  char *authorization = (char*)utils_mem_alloc(authorization_len + 1);
  sprintf(authorization, "%s Credential=%s/%s, SignedHeaders=%s, Signature=%s", algorithm, accessKeyId, credentialScope, signedHeaderNames.c_str(), signature_Hex);
  utils_mem_free(credentialScope);

  amzResult.authorization = authorization;
  amzResult.result = 0;

  // Serial.printf("amzDate=%s\n", amzResult.amzDate);
  // Serial.printf("payloadHash=%s\n", amzResult.payloadHash);
  // Serial.printf("authorization=%s\n", amzResult.authorization);

  return amzResult;
}