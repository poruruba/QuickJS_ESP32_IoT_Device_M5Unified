#ifndef _ENDPOINT_MCP_H_
#define _ENDPOINT_MCP_H_

#include <ESPAsyncWebServer.h>

AsyncWebHandler* mcp_createHandler(void);
long set_mcp_call_schema(const char *p_schema);
void clear_mcp_call_schema(void);

#endif
