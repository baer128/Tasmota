// HTTP transport substitute; compile and execute the real configuration handler.
#ifndef TMC2209_FAKE_WEB_H
#define TMC2209_FAKE_WEB_H
constexpr int HTTP_GET=0,HTTP_POST=1,BUTTON_CONFIGURATION=0;
const char HTTP_FORM_BUTTON[]="%s %s";
struct TestWebServer {
  std::map<std::string,std::string> args;
  int verb=HTTP_GET;
  int method() { return verb; }
  bool hasArg(const char* key) { return args.count(key); }
  String arg(const char* key) { return args[key]; }
};
TestWebServer test_web;
TestWebServer* Webserver=&test_web;
bool web_authorized=true;
std::string web_html;
bool HttpCheckPriviledgedAccess() { return web_authorized; }
void WSContentStart_P(const char*) { web_html.clear(); }
void WSContentSendStyle() {}
void WSContentSpaceButton(int) {}
void WSContentStop() {}
void WebServer_on(const char*,void (*)()) {}
void WSContentSend_P(const char* fmt,...) {
  char chunk[4096]; va_list ap;va_start(ap,fmt);const int n=vsnprintf(chunk,sizeof(chunk),fmt,ap);va_end(ap);
  assert(n>=0 && size_t(n)<sizeof(chunk)); web_html+=chunk;
}
#endif
