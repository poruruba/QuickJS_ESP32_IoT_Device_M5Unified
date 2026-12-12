#ifndef _MODULE_HTTP_H_
#define _MODULE_HTTP_H_

#include "module_type.h"
#include <ESPAsyncWebServer.h>

extern JsModuleEntry http_module;

long http_delegateRequest(AsyncWebServerRequest *request, const char *message, const char *mcpId = NULL);
bool http_isWaitRequest(void);

#endif
