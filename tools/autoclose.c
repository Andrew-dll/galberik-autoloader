#include <ps5/kernel.h>
#include <stdint.h>

#define SHELL_UI_UTIL_MODULE "/system_ex/common_ex/lib/libSceShellUIUtil.sprx"
#define HOME_URI "pshomeui:navigateToHome?bootCondition=psButton"

typedef struct {
  unsigned int size;
  uint32_t userId;
} LaunchByUriParam;

extern int sceKernelLoadStartModule(const char *path, size_t args,
                                    const void *argp, uint32_t flags,
                                    const void *pOpt, int *pRes);
extern int sceUserServiceInitialize(void *);
extern int sceUserServiceGetForegroundUser(int *userId);
extern int sceUserServiceGetInitialUser(int *userId);

int main(void) {
  sceUserServiceInitialize(0);
  int module = sceKernelLoadStartModule(SHELL_UI_UTIL_MODULE, 0, 0, 0, 0, 0);
  if (module < 0)
    return 1;
  int (*initialize)(void) = (int (*)(void))kernel_dynlib_dlsym(
      -1, (uint32_t)module, "sceShellUIUtilInitialize");
  int (*launch_by_uri)(const char *, LaunchByUriParam *) =
      (int (*)(const char *, LaunchByUriParam *))kernel_dynlib_dlsym(
          -1, (uint32_t)module, "sceShellUIUtilLaunchByUri");
  if (!initialize || !launch_by_uri)
    return 1;
  LaunchByUriParam param = {0};
  param.size = sizeof(param);
  initialize();
  if (sceUserServiceGetForegroundUser((int *)&param.userId) ||
      param.userId == 0 || param.userId == (uint32_t)-1)
    sceUserServiceGetInitialUser((int *)&param.userId);
  return launch_by_uri(HOME_URI, &param) ? 1 : 0;
}
