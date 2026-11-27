/*
 * Copyright 1996-2024 Cyberbotics Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     https://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Description: Steps the simulation BENCHMARK_STEPS times (default 2000) with every sensor enabled and every rotational
 *              motor moving, then quits. The controller argument selects the extra behaviour:
 *                "dump"     prints the final position of every box_<n> solid with 17 significant digits,
 *                "one-step" runs a single step (the load time of the world dominates).
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <webots/camera.h>
#include <webots/device.h>
#include <webots/lidar.h>
#include <webots/motor.h>
#include <webots/robot.h>
#include <webots/supervisor.h>

#define MAXIMUM_MOTORS 64

static void dump_positions(int count) {
  char name[32];
  for (int i = 0; i < count; ++i) {
    snprintf(name, sizeof(name), "box_%d", i);
    WbNodeRef node = wb_supervisor_node_get_from_def(name);
    if (!node)
      continue;
    const double *position = wb_supervisor_node_get_position(node);
    printf("%s %.17g %.17g %.17g\n", name, position[0], position[1], position[2]);
  }
}

int main(int argc, char **argv) {
  wb_robot_init();
  const int timeStep = (int)wb_robot_get_basic_time_step();
  const char *mode = argc > 1 ? argv[1] : "";
  const char *stepsText = getenv("BENCHMARK_STEPS");
  int steps = stepsText ? atoi(stepsText) : 2000;
  if (strcmp(mode, "one-step") == 0)
    steps = 1;

  WbDeviceTag motors[MAXIMUM_MOTORS];
  int motorCount = 0;
  for (int i = 0; i < wb_robot_get_number_of_devices(); ++i) {
    const WbDeviceTag device = wb_robot_get_device_by_index(i);
    switch (wb_device_get_node_type(device)) {
      case WB_NODE_CAMERA:
        wb_camera_enable(device, timeStep);
        break;
      case WB_NODE_LIDAR:
        wb_lidar_enable(device, timeStep);
        wb_lidar_enable_point_cloud(device);
        break;
      case WB_NODE_ROTATIONAL_MOTOR:
        if (motorCount < MAXIMUM_MOTORS)
          motors[motorCount++] = device;
        break;
      default:
        break;
    }
  }

  for (int step = 0; step < steps && wb_robot_step(timeStep) != -1; ++step) {
    const double time = wb_robot_get_time();
    for (int i = 0; i < motorCount; ++i)
      wb_motor_set_position(motors[i], 0.1 * sin(2.0 * time + 0.3 * i));
  }

  if (strcmp(mode, "dump") == 0)
    dump_positions(300);
  fflush(stdout);
  for (int i = 0; i < 3; ++i)
    wb_robot_step(timeStep);  // let the simulator read the controller output before it quits
  wb_supervisor_simulation_quit(0);
  wb_robot_cleanup();
  return 0;
}
