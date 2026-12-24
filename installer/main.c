#include <netinet/in.h>
#include <ps5/kernel.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "registry.h"
#include "launcher.h"

#define PORT 18182
#define TITLE_ID "GLBK00001"
#define APP_DIR "/user/app/" TITLE_ID
#define SYS_DIR APP_DIR "/sce_sys"
#define NOTIFY_DIR "/user/data/galberik"
#define NOTIFY_ICON NOTIFY_DIR "/icon0.png"
#define LAUNCHER_DIR NOTIFY_DIR "/launcher"

int sceNetCtlInit(void);
int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallAll(void *);
int sceSystemServiceLaunchWebBrowser(const char *, void *);
int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(int *);
int sceNotificationSend(int, bool, const char *);

static volatile int install_requested;
static int notify_user = 0xFE;

static const File *find_file(const char *path) {
  for (unsigned i = 0; i < FILE_COUNT; i++)
    if (!strcmp(files[i].path, path)) return &files[i];
  return NULL;
}

static int write_file(const char *path, const void *data, unsigned int size) {
  FILE *out = fopen(path, "wb");
  if (!out) return -1;
  int ok = fwrite(data, 1, size, out) == size;
  fclose(out);
  return ok ? 0 : -1;
}

static void write_userdata(void) {
  mkdir("/user/data", 0777);
  mkdir(NOTIFY_DIR, 0777);
  const File *icon = find_file("icon0.png");
  if (icon) write_file(NOTIFY_ICON, icon->data, icon->size);
  if (!LAUNCHER_PAYLOAD_COUNT) return;
  mkdir(LAUNCHER_DIR, 0777);
  for (unsigned i = 0; i < LAUNCHER_PAYLOAD_COUNT; i++) {
    char path[256];
    snprintf(path, sizeof(path), LAUNCHER_DIR "/%s", launch_payloads[i].name);
    write_file(path, launch_payloads[i].data, launch_payloads[i].size);
  }
}

static void notify(const char *message) {
  char payload[1024];
  snprintf(payload, sizeof(payload),
           "{\"viewTemplateType\":\"InteractiveToastTemplateB\","
           "\"channelType\":\"Downloads\","
           "\"useCaseId\":\"IDC\","
           "\"toastOverwriteType\":\"No\","
           "\"isImmediate\":true,"
           "\"priority\":100,"
           "\"viewData\":{"
           "\"icon\":{\"type\":\"Url\",\"parameters\":{\"url\":\"" NOTIFY_ICON "\"}},"
           "\"message\":{\"body\":\"%s\"},"
           "\"subMessage\":{\"body\":\"Made by Andriushka.exe\"}},"
           "\"platformViews\":{"
           "\"previewDisabled\":{\"viewData\":{"
           "\"icon\":{\"type\":\"Predefined\",\"parameters\":{\"icon\":\"download\"}},"
           "\"message\":{\"body\":\"%s\"}}}}}",
           message, message);
  sceNotificationSend(notify_user, false, payload);
}

static int is_installed(void) {
  char tag[64] = {0};
  FILE *in = fopen(SYS_DIR "/.galberik", "rb");
  if (!in) return 0;
  size_t size = fread(tag, 1, sizeof(tag) - 1, in);
  fclose(in);
  return size == strlen(ASSET_TAG) && !memcmp(tag, ASSET_TAG, size);
}

static int install_title(const char *dir) {
  uint32_t handle;
  if (!kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &handle)) {
    int (*install)(const char *, const char *, void *) =
        (void *)kernel_dynlib_resolve(-1, handle, "Wudg3Xe3heE");
    if (install) return install(TITLE_ID, dir, 0);
  }
  return sceAppInstUtilAppInstallAll(0);
}

static int install_app(void) {
  if (is_installed()) return 0;
  const File *param = find_file("param.json");
  const File *icon = find_file("icon0.png");
  if (!param || !icon) return -1;
  mkdir("/user/app", 0755);
  mkdir(APP_DIR, 0755);
  mkdir(SYS_DIR, 0755);
  if (write_file(SYS_DIR "/param.json", param->data, param->size) ||
      write_file(SYS_DIR "/icon0.png", icon->data, icon->size))
    return -1;
  if (sceAppInstUtilInitialize()) return -1;
  int err = install_title("/user/app/");
  sceAppInstUtilTerminate();
  if (err) return err;
  FILE *marker = fopen(SYS_DIR "/.galberik", "wb");
  if (marker) {
    fputs(ASSET_TAG, marker);
    fclose(marker);
  }
  return 0;
}

static void send_all(int fd, const void *data, size_t size) {
  const char *p = data;
  while (size) {
    ssize_t n = write(fd, p, size);
    if (n <= 0) return;
    p += n;
    size -= (size_t)n;
  }
}

static void respond(int fd, const char *status, const char *type, const void *body, size_t size) {
  char head[256];
  int len = snprintf(head, sizeof(head),
                     "HTTP/1.0 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
                     status, type, size);
  send_all(fd, head, (size_t)len);
  if (size) send_all(fd, body, size);
}

static const char *mime_type(const char *path) {
  const char *ext = strrchr(path, '.');
  if (!ext) return "application/octet-stream";
  if (!strcmp(ext, ".html")) return "text/html; charset=utf-8";
  if (!strcmp(ext, ".js")) return "text/javascript";
  if (!strcmp(ext, ".appcache")) return "text/cache-manifest";
  if (!strcmp(ext, ".png")) return "image/png";
  return "application/octet-stream";
}

static void *handle_client(void *arg) {
  int fd = (int)(intptr_t)arg;
  char request[1024];
  ssize_t size = read(fd, request, sizeof(request) - 1);
  if (size <= 0) {
    close(fd);
    return NULL;
  }
  request[size] = 0;
  if (strncmp(request, "GET ", 4)) {
    respond(fd, "405 Method Not Allowed", "text/plain", "GET only", sizeof("GET only") - 1);
    close(fd);
    return NULL;
  }
  char *path = request + 4;
  path[strcspn(path, " ?")] = 0;
  if (!strcmp(path, "/install")) {
    int err = install_app();
    notify(err ? "Installation failed" : "Installation complete");
    const char *body = err ? "install failed" : "installed";
    respond(fd, err ? "500 Internal Server Error" : "200 OK", "text/plain", body, strlen(body));
    if (!err) install_requested = 1;
  } else {
    if (!strcmp(path, "/")) path = "/index.html";
    const File *file = find_file(path);
    if (file) respond(fd, "200 OK", mime_type(path), file->data, file->size);
    else respond(fd, "404 Not Found", "text/plain", "not found", sizeof("not found") - 1);
  }
  close(fd);
  return NULL;
}

int main(void) {
  signal(SIGPIPE, SIG_IGN);
  sceUserServiceInitialize(0);
  int foreground_user = -1;
  if (sceUserServiceGetForegroundUser(&foreground_user) == 0 && foreground_user >= 0)
    notify_user = foreground_user;
  write_userdata();
  notify("Galberik Autoloader started");
  sceNetCtlInit();
  int server = socket(AF_INET, SOCK_STREAM, 0);
  if (server < 0) {
    notify("Server startup failed");
    return 1;
  }
  int reuse = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_len = sizeof(addr);
  addr.sin_family = AF_INET;
  addr.sin_port = htons(PORT);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) || listen(server, 16)) {
    notify("Server startup failed");
    close(server);
    return 1;
  }
  char url[32];
  snprintf(url, sizeof(url), "http://127.0.0.1:%d/", PORT);
  sceSystemServiceLaunchWebBrowser(url, 0);
  struct pollfd watch = { .fd = server, .events = POLLIN };
  while (!install_requested) {
    if (poll(&watch, 1, 100) <= 0) continue;
    int client = accept(server, NULL, NULL);
    if (client < 0) continue;
    pthread_t thread;
    if (pthread_create(&thread, NULL, handle_client, (void *)(intptr_t)client))
      handle_client((void *)(intptr_t)client);
    else
      pthread_detach(thread);
  }
  usleep(200000);
  close(server);
  return 0;
}
