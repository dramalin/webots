#include <webots/lidar.h>
#include <webots/robot.h>
#include <webots/supervisor.h>

#include "../../../lib/ts_assertion.h"
#include "../../../lib/ts_utils.h"

#include <math.h>
#include <stdio.h>

#define TIME_STEP 32
#define INITIAL_RESOLUTION 512

static void check_range_image(WbDeviceTag lidar, int resolution, double min_range, double max_range) {
  const float *image = wb_lidar_get_range_image(lidar);
  ts_assert_pointer_not_null((void *)image, "Cannot retrieve the range image pointer.");
  const WbLidarPoint *points = wb_lidar_get_point_cloud(lidar);
  ts_assert_pointer_not_null((void *)points, "Cannot retrieve the point cloud pointer.");
  for (int i = 0; i < resolution; ++i) {
    ts_assert_boolean_equal(isinf(image[i]) || (isfinite(image[i]) && image[i] >= min_range && image[i] <= max_range),
                            "Range image value %d is %f, expected a value in [%f, %f] or infinity.", i, image[i], min_range,
                            max_range);
    ts_assert_boolean_equal(isfinite(points[i].x) || isinf(image[i]), "Point %d of the point cloud is not finite.", i);
  }
}

int main(int argc, char **argv) {
  ts_setup(argv[0]);

  WbDeviceTag lidar = wb_robot_get_device("lidar");
  wb_lidar_enable(lidar, TIME_STEP);
  wb_lidar_enable_point_cloud(lidar);

  WbNodeRef lidar_node = wb_supervisor_node_get_from_def("LIDAR");
  WbFieldRef resolution_field = wb_supervisor_node_get_field(lidar_node, "horizontalResolution");
  const double min_range = wb_lidar_get_min_range(lidar);
  const double max_range = wb_lidar_get_max_range(lidar);

  wb_robot_step(TIME_STEP);
  wb_robot_step(TIME_STEP);
  ts_assert_int_equal(wb_lidar_get_horizontal_resolution(lidar), INITIAL_RESOLUTION, "Unexpected initial resolution.");
  check_range_image(lidar, INITIAL_RESOLUTION, min_range, max_range);

  // a runtime change of 'horizontalResolution' only takes effect after reloading the world: the buffers must keep
  // matching the resolution the Lidar was set up with
  const int new_resolutions[] = {1024, 256};
  for (int i = 0; i < 2; ++i) {
    wb_supervisor_field_set_sf_int32(resolution_field, new_resolutions[i]);
    for (int step = 0; step < 5; ++step) {
      wb_robot_step(TIME_STEP);
      ts_assert_int_equal(wb_lidar_get_horizontal_resolution(lidar), INITIAL_RESOLUTION,
                          "The resolution should not change before the world is reloaded.");
      check_range_image(lidar, INITIAL_RESOLUTION, min_range, max_range);
    }
  }

  // toggling the point cloud must keep working
  wb_lidar_disable_point_cloud(lidar);
  wb_robot_step(TIME_STEP);
  wb_lidar_enable_point_cloud(lidar);
  wb_robot_step(TIME_STEP);
  wb_robot_step(TIME_STEP);
  check_range_image(lidar, INITIAL_RESOLUTION, min_range, max_range);

  ts_send_success();
  return EXIT_SUCCESS;
}
