// webshim.h -- the setup page's HTTP server (Task 59 Stage 3) on ESP-IDF's esp_http_server, which comes with the
// ESP32 core. Why: Arduino's WebServer serves one connection at a time and, once it has accepted one, waits up to 5 s
// (HTTP_MAX_DATA_WAIT, a fixed #define) for that client's request. Browsers open spare connections in advance, so a
// request on another connection (the drive panel's heartbeat) could wait seconds: in Task 59 Stage 3 run 1 the
// heartbeat stopped for 503 ms after 1.7 s of driving. esp_http_server watches every open socket at once.
//
// The httpd task only moves bytes. Each request is handed to loop() (serve()), which runs the same handler functions
// as before with the same calls (arg, send, sendHeader, send_P), so every settings and drive change still happens in
// loop() and nothing new runs in parallel with it. The httpd task waits for loop()'s answer (a pass is ~2 ms).
#pragma once
#include <Arduino.h>
#include "esp_http_server.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lpprof.h"          // gWebNote (Task 60 trace)

class WebShim;
static WebShim *gWebShim = nullptr;

class WebShim {
 public:
  struct Route { const char *uri; httpd_method_t method; void (*fn)(); };

  bool start(const Route *routes, int n) {
    done = xSemaphoreCreateBinary();
    if (!done) return false;
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.server_port = 80;
    c.max_uri_handlers = n + 2;
    c.lru_purge_enable = true;          // a new connection may close the least recently used one
    c.stack_size = 6144;
    c.recv_wait_timeout = 5;
    c.send_wait_timeout = 5;
    c.open_fn = onOpen;                 // Task 60 trace: connections opened and closed
    c.close_fn = onClose;
    gWebShim = this;
    if (httpd_start(&h, &c) != ESP_OK) { h = nullptr; return false; }
    for (int i = 0; i < n; i++) {
      httpd_uri_t u = {};
      u.uri = routes[i].uri; u.method = routes[i].method; u.handler = onReq; u.user_ctx = (void *)&routes[i];
      httpd_register_uri_handler(h, &u);
    }
    return true;
  }
  void stop() {
    closing = true;
    if (st == PENDING) {                // a request waiting: answer it, then stop
      portENTER_CRITICAL(&mux); bool mine = st == PENDING; if (mine) st = BUSY; portEXIT_CRITICAL(&mux);
      if (mine) { reset(); code = 503; out = "setup mode ended\n"; st = ANSWERED; xSemaphoreGive(done); }
    }
    if (h) httpd_stop(h);              // waits for the httpd task to finish what it is sending
    h = nullptr;
    gWebShim = nullptr;
    if (done) { vSemaphoreDelete(done); done = nullptr; }
  }
  // loop(): answer the waiting request, if any
  void serve() {
    if (st != PENDING) return;
    portENTER_CRITICAL(&mux); bool go = st == PENDING; if (go) st = BUSY; portEXIT_CRITICAL(&mux);
    if (!go) return;
    reset();
    uint32_t t0 = (uint32_t)esp_timer_get_time();
    gWebNote[0] = 0;
    fn();
    served++;
    if (trace) {
      uint32_t t1 = (uint32_t)esp_timer_get_time();
      char bh[40] = "";
      if (!strcmp(uri, "/api/drive")) {   // verb, slider and sequence number; the page token left out
        char v[12] = "", tk[20] = "", sl[12] = "", sq[12] = "";
        sscanf(body.c_str(), "%11s %19s %11s %11s", v, tk, sl, sq);
        snprintf(bh, sizeof bh, " %s %s seq %s", v, sl, sq[0] ? sq : "-");
      }
      Serial.printf("# rq %s%s fd %d | arrived t=%lu ms, waited %lu us for loop(), handled in %lu us | %d %s\n", uri, bh, fd,
                    (unsigned long)(arrUs / 1000), (unsigned long)(t0 - arrUs), (unsigned long)(t1 - t0), code, gWebNote);
    }
    st = ANSWERED;
    xSemaphoreGive(done);
  }
  // loop(): print the connection events and send times the httpd task noted (trace on)
  void drain() {
    while (evR != evW) {
      Ev e = ev[evR % EVN];
      evR++;
      if (!trace) continue;
      if (e.kind == 'O') Serial.printf("# web conn open fd %d t=%lu ms\n", e.fd, (unsigned long)(e.us / 1000));
      else if (e.kind == 'C') Serial.printf("# web conn close fd %d t=%lu ms\n", e.fd, (unsigned long)(e.us / 1000));
      else Serial.printf("# web sent fd %d t=%lu ms in %lu us rc %ld\n", e.fd, (unsigned long)(e.us / 1000), (unsigned long)e.v, (long)e.rc);
    }
    if (evLost) { Serial.printf("# web trace: %lu events lost\n", (unsigned long)evLost); evLost = 0; }
  }
  bool trace = false;
  bool idle() const { return st == IDLE; }

  // for the handlers (the subset of Arduino's WebServer they use)
  String arg(const char *) { return body; }
  const char *remoteIp() const { return ip; }
  void sendHeader(const char *k, const char *v) { if (nh < 4) { hk[nh] = k; hv[nh] = v; nh++; } }
  void send(int c, const char *t, const String &s) { code = c; type = t; out = s; bin = nullptr; }
  void send(int c, const char *t, const char *s) { code = c; type = t; out = s; bin = nullptr; }
  void send_P(int c, const char *t, const char *data, size_t len) { code = c; type = t; out = ""; bin = data; binLen = len; }

  uint32_t served = 0, abandoned = 0;

 private:
  enum { IDLE, PENDING, BUSY, ANSWERED };
  httpd_handle_t h = nullptr;
  SemaphoreHandle_t done = nullptr;
  portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  volatile int st = IDLE;
  volatile bool closing = false;
  void (*fn)() = nullptr;
  String body;
  char ip[48] = "?";
  int code = 200;
  String type, out, hk[4], hv[4];
  int nh = 0;
  const char *bin = nullptr;
  size_t binLen = 0;
  const char *uri = "";
  int fd = -1;
  uint32_t arrUs = 0;
  struct Ev { char kind; int fd; uint32_t us, v; long rc; };
  static const int EVN = 64;
  Ev ev[EVN];
  volatile uint32_t evW = 0, evR = 0, evLost = 0;
  void note(char k, int f, uint32_t v = 0, long rc = 0) {   // httpd task only (single writer)
    if (evW - evR >= (uint32_t)EVN) { evLost++; return; }
    Ev &e = ev[evW % EVN];
    e.kind = k; e.fd = f; e.us = (uint32_t)esp_timer_get_time(); e.v = v; e.rc = rc;
    __sync_synchronize();
    evW++;
  }
  // Task 60: TCP_NODELAY. The server writes the head and the body of a reply separately; with Nagle on, the body
  // waited for the PC's delayed ACK, and every reply came back ~60 ms late (Stage 1: node done in <1 ms, page 66 ms).
  static esp_err_t onOpen(httpd_handle_t, int f) {
    int one = 1;
    setsockopt(f, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    if (gWebShim) gWebShim->note('O', f);
    return ESP_OK;
  }
  static void onClose(httpd_handle_t, int f) { if (gWebShim) gWebShim->note('C', f); close(f); }

  void reset() { code = 200; type = "text/plain"; out = ""; bin = nullptr; binLen = 0; nh = 0; }

  static const char *status(int c) {
    switch (c) { case 200: return "200 OK"; case 404: return "404 Not Found"; case 413: return "413 Payload Too Large";
      case 500: return "500 Internal Server Error"; default: return "503 Service Unavailable"; }
  }
  static void peer(httpd_req_t *r, char *o, size_t n) {
    snprintf(o, n, "?");
    struct sockaddr_storage a; socklen_t al = sizeof a;
    if (getpeername(httpd_req_to_sockfd(r), (struct sockaddr *)&a, &al) != 0) return;
    if (a.ss_family == AF_INET) {
      const uint8_t *p = (const uint8_t *)&((struct sockaddr_in *)&a)->sin_addr;
      snprintf(o, n, "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
    } else {
      const uint8_t *p = (const uint8_t *)&((struct sockaddr_in6 *)&a)->sin6_addr;   // IPv4 mapped: ::ffff:a.b.c.d
      snprintf(o, n, "%u.%u.%u.%u", p[12], p[13], p[14], p[15]);
    }
  }
  // the httpd task
  static esp_err_t onReq(httpd_req_t *r) {
    WebShim *s = gWebShim;
    if (!s || s->closing) { httpd_resp_set_status(r, status(503)); httpd_resp_sendstr(r, "setup mode is ending\n"); return ESP_OK; }
    int len = r->content_len;
    if (len > 8000) { httpd_resp_set_status(r, status(413)); httpd_resp_sendstr(r, "too long\n"); return ESP_OK; }
    String b;
    b.reserve(len + 1);
    char buf[512];
    int got = 0;
    while (got < len) {
      int k = httpd_req_recv(r, buf, (size_t)(len - got) < sizeof buf ? (size_t)(len - got) : sizeof buf);
      if (k == HTTPD_SOCK_ERR_TIMEOUT) continue;
      if (k <= 0) return ESP_FAIL;
      b.concat(buf, k);
      got += k;
    }
    // st is IDLE here: loop() touches the request only while it is PENDING or BUSY
    s->fn = ((const Route *)r->user_ctx)->fn;
    s->uri = ((const Route *)r->user_ctx)->uri;
    s->fd = httpd_req_to_sockfd(r);
    s->arrUs = (uint32_t)esp_timer_get_time();
    s->body = b;
    peer(r, s->ip, sizeof s->ip);
    xSemaphoreTake(s->done, 0);
    s->st = PENDING;
    if (xSemaphoreTake(s->done, pdMS_TO_TICKS(3000)) != pdTRUE) {
      portENTER_CRITICAL(&s->mux); bool drop = s->st == PENDING; if (drop) s->st = IDLE; portEXIT_CRITICAL(&s->mux);
      if (drop) {                        // loop() never took it
        s->abandoned++;
        httpd_resp_set_status(r, status(503)); httpd_resp_sendstr(r, "busy\n");
        return ESP_OK;
      }
      xSemaphoreTake(s->done, portMAX_DELAY);   // loop() is answering it now
    }
    httpd_resp_set_status(r, status(s->code));
    httpd_resp_set_type(r, s->type.c_str());
    for (int i = 0; i < s->nh; i++) httpd_resp_set_hdr(r, s->hk[i].c_str(), s->hv[i].c_str());
    uint32_t ts = (uint32_t)esp_timer_get_time();
    esp_err_t e = s->bin ? httpd_resp_send(r, s->bin, s->binLen) : httpd_resp_send(r, s->out.c_str(), s->out.length());
    if (s->trace) s->note('S', httpd_req_to_sockfd(r), (uint32_t)esp_timer_get_time() - ts, (long)e);
    s->st = IDLE;
    return e;
  }
};
