/* hac4889 自作HTTPサーバ: パネル配信＋映像中継(:8001/snapshot)＋PTZ操作(/dev/ptz)。
 * busybox httpd が無いので全部これ1本で担う。:8080 で待ち受け、接続ごとに fork。
 * build: zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -Os -static -s -o camserver camserver.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define LISTEN_PORT 8080
#define CAM_PORT    8001
#define STEP        20

static const char *PANEL =
"<!doctype html><html lang='ja'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>hac4889</title><style>"
"body{margin:0;padding:16px;background:#0e0f13;color:#e8e8ea;font-family:system-ui,sans-serif;"
"display:flex;flex-direction:column;align-items:center;gap:14px}"
"h1{font-size:18px;margin:4px}#live{width:100%;max-width:640px;aspect-ratio:16/9;background:#000;border-radius:10px;object-fit:contain}"
".pad{display:grid;grid-template-columns:repeat(3,64px);grid-template-rows:repeat(3,64px);gap:8px}"
".pad button{font-size:22px;border:0;border-radius:10px;background:#1a1c22;color:#e8e8ea}"
".pad button:active{background:#4a9}.u{grid-area:1/2}.l{grid-area:2/1}.r{grid-area:2/3}.d{grid-area:3/2}"
".row button{padding:10px 16px;border:0;border-radius:10px;background:#1a1c22;color:#e8e8ea;font-size:15px}"
"#msg{min-height:18px;font-size:13px;color:#9aa}</style></head><body>"
"<h1>hac4889 control panel</h1><img id='live' alt='live'>"
"<div class='pad'><button class='u' onclick=ptz('up')>&#9650;</button>"
"<button class='l' onclick=ptz('left')>&#9664;</button>"
"<button class='r' onclick=ptz('right')>&#9654;</button>"
"<button class='d' onclick=ptz('down')>&#9660;</button></div>"
"<div class='row'><button onclick=shot()>&#128247; save</button></div><div id=msg></div>"
"<script>var m=document.getElementById('msg'),v=document.getElementById('live');"
"function r(){v.src='/live.jpg?t='+Date.now()}v.onerror=function(){m.textContent='waiting video...'};"
"setInterval(r,1000);r();"
"function ptz(d){m.textContent=d;fetch('/ptz?dir='+d).then(x=>x.text()).then(t=>m.textContent=t).catch(()=>m.textContent='ptz fail')}"
"function shot(){var a=document.createElement('a');a.href='/shot?t='+Date.now();a.download='snapshot.jpg';a.click();m.textContent='saved'}"
"</script></body></html>";

static void writeall(int fd, const char *b, int n)
{
    int w;
    while (n > 0 && (w = write(fd, b, n)) > 0) { b += w; n -= n < w ? n : w; }
}

/* ヘッダから Content-Length を取る（大小無視） */
static long clen_of(const unsigned char *h, int n)
{
    const char *k = "content-length:";
    for (int i = 0; i + 15 < n; i++) {
        int j = 0;
        while (j < 15 && (h[i+j]|0x20) == (unsigned char)k[j]) j++;
        if (j == 15) { const char *p = (const char*)h + i + 15; while (*p==' ') p++; return atol(p); }
    }
    return -1;
}

/* :8001/snapshot を取得。body を malloc して *out に、長さを返す。失敗 -1 */
static int fetch_snapshot(unsigned char **out)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval tv = { 4, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET; a.sin_port = htons(CAM_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr*)&a, sizeof a) < 0) { close(fd); return -1; }
    const char *req = "GET /snapshot HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n";
    writeall(fd, req, strlen(req));
    unsigned char *buf = NULL; int len = 0, cap = 0, hdr = 0; long cl = -1;
    for (;;) {
        if (cap - len < 4096) { cap = cap ? cap*2 : 16384; unsigned char *t = realloc(buf, cap); if (!t) { free(buf); close(fd); return -1; } buf = t; }
        int n = read(fd, buf + len, cap - len);
        if (n <= 0) break;
        len += n;
        if (!hdr) for (int i = 0; i+3 < len; i++) if (buf[i]=='\r'&&buf[i+1]=='\n'&&buf[i+2]=='\r'&&buf[i+3]=='\n') { hdr = i+4; cl = clen_of(buf, i); break; }
        if (hdr && cl >= 0 && len >= hdr + (int)cl) break;
    }
    close(fd);
    if (!hdr || len < 12 || memcmp(buf,"HTTP/1.",7) || memcmp(buf+9,"200",3)) { free(buf); return -1; }
    int blen = len - hdr; if (cl >= 0 && cl < blen) blen = cl;
    memmove(buf, buf + hdr, blen);
    *out = buf; return blen;
}

/* PTZ: dir に STEP ぶん相対移動 */
static int ptz(const char *dir)
{
    int fd = open("/dev/ptz", O_RDWR);
    if (fd < 0) return -1;
    int r[4] = {0}, p[4] = {0};
    if (ioctl(fd, 0x81, r) < 0 || ioctl(fd, 0x82, p) < 0) { close(fd); return -1; }
    int x = p[0], y = p[1];
    if (!strcmp(dir,"up")) y -= STEP; else if (!strcmp(dir,"down")) y += STEP;
    else if (!strcmp(dir,"left")) x -= STEP; else if (!strcmp(dir,"right")) x += STEP;
    else { close(fd); return -1; }
    if (x < 0) x = 0; if (y < 0) y = 0; if (x > r[0]) x = r[0]; if (y > r[1]) y = r[1];
    int mv[4] = { x, y, 0, 0 };
    int ret = ioctl(fd, 0x83, mv);
    close(fd);
    return ret < 0 ? -1 : 0;
}

static void send_img(int c, int dl)
{
    unsigned char *img; int n = fetch_snapshot(&img);
    if (n < 0) { const char *e = "HTTP/1.0 503 no video\r\nContent-Length:0\r\n\r\n"; writeall(c, e, strlen(e)); return; }
    char h[256];
    int hn = snprintf(h, sizeof h, "HTTP/1.0 200 OK\r\nContent-Type: image/jpeg\r\nContent-Length: %d\r\nCache-Control: no-cache\r\n%s\r\n",
                      n, dl ? "Content-Disposition: attachment; filename=snapshot.jpg\r\n" : "");
    writeall(c, h, hn); writeall(c, (char*)img, n); free(img);
}

static void handle(int c)
{
    char buf[1024]; int n = read(c, buf, sizeof buf - 1);
    if (n <= 0) return;
    buf[n] = 0;
    if (strncmp(buf, "GET ", 4)) return;
    char *path = buf + 4, *sp = strchr(path, ' ');
    if (sp) *sp = 0;

    if (!strcmp(path, "/") || !strncmp(path, "/index", 6)) {
        char h[128]; int hn = snprintf(h, sizeof h, "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\n\r\n", (int)strlen(PANEL));
        writeall(c, h, hn); writeall(c, PANEL, strlen(PANEL));
    } else if (!strncmp(path, "/live.jpg", 9)) {
        send_img(c, 0);
    } else if (!strncmp(path, "/shot", 5)) {
        send_img(c, 1);
    } else if (!strncmp(path, "/ptz", 4)) {
        char *d = strstr(path, "dir="); char dir[16] = "";
        if (d) { d += 4; int i = 0; while (d[i] && d[i] != '&' && i < 15) { dir[i] = d[i]; i++; } dir[i] = 0; }
        int ok = ptz(dir);
        char body[64]; int bn = snprintf(body, sizeof body, "%s %s", ok == 0 ? "moved" : "fail", dir);
        char h[128]; int hn = snprintf(h, sizeof h, "HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\n\r\n", bn);
        writeall(c, h, hn); writeall(c, body, bn);
    } else {
        const char *e = "HTTP/1.0 404 Not Found\r\nContent-Length:0\r\n\r\n"; writeall(c, e, strlen(e));
    }
}

int main(void)
{
    signal(SIGCHLD, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { perror("socket"); return 1; }
    int one = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET; a.sin_port = htons(LISTEN_PORT); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr*)&a, sizeof a) < 0) { perror("bind"); return 1; }
    if (listen(s, 8) < 0) { perror("listen"); return 1; }
    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) continue;
        if (fork() == 0) { close(s); handle(c); close(c); _exit(0); }
        close(c);
    }
}
