/*
 * Description:  Checks that the absolute position of the nodes nested under a moving Solid stays up to date when the Solid
 *               moves several times, with or without its descendants being read in between. The chain goes through Pose,
 *               Solid, HingeJoint and Slot nodes, and each Solid has a Pose bounding object.
 */

#include <math.h>

#include <webots/robot.h>
#include <webots/supervisor.h>

#include "../../../lib/ts_assertion.h"
#include "../../../lib/ts_utils.h"

#define DELTA 1e-9

static int time_step;
static WbNodeRef top, mid, deep, deep_bounding_object, top_bounding_object;
static WbFieldRef top_translation, top_rotation, mid_translation;

// offsets in the TOP Solid frame, see pose_matrix_invalidation.wbt
static const double TOP_TO_MID_PARENT[3] = {0.1, 0.1, 0.1};
static const double MID_TO_DEEP[3] = {0.1, 0.2, 0.2};
static const double MID_TO_DEEP_BOUNDING_OBJECT[3] = {0.11, 0.1, 0.1};
static const double TOP_TO_TOP_BOUNDING_OBJECT[3] = {0.01, 0.0, 0.0};

// current values set on the TOP and MID Solids
static double top_position[3] = {0.0, 0.0, 1.0};
static double top_angle = 0.0;  // around the z-axis
static double mid_position[3] = {0.1, 0.0, 0.0};

static void expected_position(const double offset_in_top[3], double result[3]) {
  const double c = cos(top_angle);
  const double s = sin(top_angle);
  result[0] = top_position[0] + c * offset_in_top[0] - s * offset_in_top[1];
  result[1] = top_position[1] + s * offset_in_top[0] + c * offset_in_top[1];
  result[2] = top_position[2] + offset_in_top[2];
}

static void sum(const double a[3], const double b[3], double result[3]) {
  for (int i = 0; i < 3; ++i)
    result[i] = a[i] + b[i];
}

static void assert_position(WbNodeRef node, const double offset_in_top[3], const char *node_name, const char *case_name) {
  double expected[3];
  expected_position(offset_in_top, expected);
  const double *position = wb_supervisor_node_get_position(node);
  ts_assert_vec3_in_delta(position[0], position[1], position[2], expected[0], expected[1], expected[2], DELTA,
                          "%s: wrong %s position (%g, %g, %g) instead of (%g, %g, %g)", case_name, node_name, position[0],
                          position[1], position[2], expected[0], expected[1], expected[2]);
}

static void assert_mid_position(const char *case_name) {
  double offset[3];
  sum(TOP_TO_MID_PARENT, mid_position, offset);
  assert_position(mid, offset, "MID", case_name);
}

static void assert_deep_bounding_object_position(const char *case_name) {
  double offset[3];
  sum(TOP_TO_MID_PARENT, mid_position, offset);
  sum(offset, MID_TO_DEEP_BOUNDING_OBJECT, offset);
  assert_position(deep_bounding_object, offset, "BO_DEEP", case_name);
}

static void assert_all_positions(const char *case_name) {
  double offset[3];
  sum(TOP_TO_MID_PARENT, mid_position, offset);
  sum(offset, MID_TO_DEEP, offset);
  assert_position(deep, offset, "DEEP", case_name);
  assert_deep_bounding_object_position(case_name);
  assert_mid_position(case_name);
  assert_position(top_bounding_object, TOP_TO_TOP_BOUNDING_OBJECT, "BO_TOP", case_name);
}

static void move_top(double x, double y, double z) {
  top_position[0] = x;
  top_position[1] = y;
  top_position[2] = z;
  wb_supervisor_field_set_sf_vec3f(top_translation, top_position);
}

static void rotate_top(double angle) {
  top_angle = angle;
  const double rotation[4] = {0.0, 0.0, 1.0, angle};
  wb_supervisor_field_set_sf_rotation(top_rotation, rotation);
}

static void move_mid(double x, double y, double z) {
  mid_position[0] = x;
  mid_position[1] = y;
  mid_position[2] = z;
  wb_supervisor_field_set_sf_vec3f(mid_translation, mid_position);
}

static WbNodeRef get_node(const char *def) {
  WbNodeRef node = wb_supervisor_node_get_from_def(def);
  ts_assert_pointer_not_null(node, "Node %s not found", def);
  return node;
}

int main(int argc, char **argv) {
  ts_setup(argv[0]);
  time_step = (int)wb_robot_get_basic_time_step();

  top = get_node("TOP");
  mid = get_node("MID");
  deep = get_node("DEEP");
  deep_bounding_object = get_node("BO_DEEP");
  top_bounding_object = get_node("BO_TOP");
  top_translation = wb_supervisor_node_get_field(top, "translation");
  top_rotation = wb_supervisor_node_get_field(top, "rotation");
  mid_translation = wb_supervisor_node_get_field(mid, "translation");

  wb_robot_step(time_step);
  assert_all_positions("initial");

  // two moves with no read in between: the second move finds the subtree already dirty
  move_top(0.5, 0.0, 1.0);
  wb_robot_step(time_step);
  move_top(0.5, 0.5, 1.0);
  wb_robot_step(time_step);
  assert_all_positions("two moves without read");

  // the descendants are read between the two moves
  move_top(1.0, 0.5, 1.0);
  wb_robot_step(time_step);
  assert_all_positions("first move with read");
  move_top(1.0, 1.0, 1.5);
  wb_robot_step(time_step);
  assert_all_positions("second move with read");

  // only an intermediate Solid is read between the two moves
  move_top(1.5, 1.0, 1.5);
  wb_robot_step(time_step);
  assert_mid_position("first move with intermediate read");
  move_top(1.5, 1.5, 2.0);
  wb_robot_step(time_step);
  assert_all_positions("second move with intermediate read");

  // only a bounding object Pose is read between the two moves
  move_top(2.0, 1.5, 2.0);
  wb_robot_step(time_step);
  assert_deep_bounding_object_position("first move with bounding object read");
  move_top(2.0, 2.0, 2.5);
  wb_robot_step(time_step);
  assert_all_positions("second move with bounding object read");

  // an ancestor and a descendant move in the same step, in both orders
  move_top(2.5, 2.0, 2.5);
  move_mid(0.2, 0.0, 0.0);
  wb_robot_step(time_step);
  assert_all_positions("top then mid in the same step");
  move_mid(0.2, 0.3, 0.0);
  move_top(2.5, 2.5, 3.0);
  wb_robot_step(time_step);
  assert_all_positions("mid then top in the same step");

  // translation and rotation of the same Solid change in the same step
  move_top(3.0, 2.5, 3.0);
  rotate_top(M_PI_2);
  wb_robot_step(time_step);
  assert_all_positions("translation and rotation in the same step");

  // a descendant moves first and is still dirty when its ancestor moves in a later step
  move_mid(0.2, 0.3, 0.4);
  wb_robot_step(time_step);
  move_top(3.0, 3.0, 3.5);
  wb_robot_step(time_step);
  assert_all_positions("mid then top in consecutive steps");

  ts_send_success();
  return EXIT_SUCCESS;
}
