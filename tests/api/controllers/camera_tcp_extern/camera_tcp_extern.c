#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <webots/camera.h>
#include <webots/robot.h>
#include <webots/supervisor.h>
#include "../../../lib/ts_assertion.h"
#include "../../../lib/ts_utils.h"

#include <sys/types.h>
#include <unistd.h>
#define TIME_STEP 32
#define STEPS_COUNT 20

static void check_red(const unsigned char *image, int width, int x, int y) {
  const int red = wb_camera_image_get_red(image, width, x, y);
  const int green = wb_camera_image_get_green(image, width, x, y);
  const int blue = wb_camera_image_get_blue(image, width, x, y);
  ts_assert_boolean_equal(red > 150 && green < 10 && blue < 10,
                          "Wrong color at (%d, %d): got (%d, %d, %d), expected a saturated red.", x, y, red, green, blue);
}

int main(int argc, char **argv) {
  if (argc == 1) {  // launched by Webots: start the TCP controller and keep the simulation running meanwhile
    wb_robot_init();
    // the name of the instance folder (".../<port>/") is the TCP port Webots listens on
    const char *instance_path = getenv("WEBOTS_INSTANCE_PATH");
    if (!instance_path || !instance_path[0]) {
      fprintf(stderr, "Failure: WEBOTS_INSTANCE_PATH is not defined.\n");
      return EXIT_FAILURE;
    }
    char instance_folder[256];
    snprintf(instance_folder, sizeof(instance_folder), "%s", instance_path);
    char *port_end = instance_folder + strlen(instance_folder) - 1;
    while (port_end > instance_folder && *port_end == '/')
      *port_end-- = '\0';
    const char *last_slash = strrchr(instance_folder, '/');
    const char *port = last_slash ? last_slash + 1 : instance_folder;
    char url[64];
    snprintf(url, sizeof(url), "WEBOTS_CONTROLLER_URL=tcp://localhost:%s/tcp_camera", port);
    putenv(url);
    putenv("WEBOTS_ROBOT_ID=");  // clear environment variables set by Webots
    putenv("WEBOTS_INSTANCE_PATH=");
    putenv("WEBOTS_ROBOT_NAME=");
#ifdef _WIN32
    STARTUPINFO si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcess(NULL, "camera_tcp_extern.exe tcp", NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
      printf("CreateProcess failed (%lu).\n", GetLastError());
      return EXIT_FAILURE;
    }
#else
    pid_t pid = fork();
    if (pid == 0) {
      if (system("./camera_tcp_extern tcp") != -1)
        return EXIT_SUCCESS;
      else
        return EXIT_FAILURE;
    }
#endif
    for (int i = 0; i < STEPS_COUNT + 5; i++)
      wb_robot_step(TIME_STEP);
#ifdef _WIN32
    while (WaitForSingleObject(pi.hProcess, 0.1) != 0)
      wb_robot_step(TIME_STEP);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
#endif
    wb_robot_cleanup();
    return EXIT_SUCCESS;
  }
  ts_setup(argv[0]);
  ts_assert_string_equal(wb_robot_get_name(), "tcp_camera", "TCP controller connected to wrong robot.");
  WbDeviceTag camera = wb_robot_get_device("camera");
  ts_assert_boolean_equal(camera, "Camera device cannot be get.");
  wb_camera_enable(camera, TIME_STEP);
  const int width = wb_camera_get_width(camera);
  const int height = wb_camera_get_height(camera);
  ts_assert_int_equal(width, 640, "Unexpected camera width: %d.", width);
  ts_assert_int_equal(height, 480, "Unexpected camera height: %d.", height);
  // the 1.2 MB image does not fit in a single 4 KB read: every pixel must survive the reassembly
  for (int i = 0; i < STEPS_COUNT; i++) {
    wb_robot_step(TIME_STEP);
    const unsigned char *image = wb_camera_get_image(camera);
    check_red(image, width, 0, 0);
    check_red(image, width, width / 2, height / 2);
    check_red(image, width, width - 1, height / 2);
    check_red(image, width, width - 1, height - 1);
  }
  // we need to disable synchronization otherwise this controller will block the simulation when exiting
  WbFieldRef synchronization_field = wb_supervisor_node_get_field(wb_supervisor_node_get_self(), "synchronization");
  wb_supervisor_field_set_sf_bool(synchronization_field, false);
  wb_robot_step(TIME_STEP);
  ts_send_success();
  return EXIT_SUCCESS;
}
