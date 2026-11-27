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

#include <webots/robot.h>
#include <webots/supervisor.h>

#include "../../../lib/ts_assertion.h"
#include "../../../lib/ts_utils.h"

#define TIME_STEP 32

static WbNodeRef slider;

// pushes the slider along x and returns its speed after 10 steps: it stays close to 1 without friction
static double push_and_measure_speed() {
  // the contacts of the next step are computed at the end of the current one, so a change of the contact properties
  // is effective one step after it was made
  wb_robot_step(TIME_STEP);
  const double velocity[6] = {1, 0, 0, 0, 0, 0};
  wb_supervisor_node_set_velocity(slider, velocity);
  wb_robot_step(10 * TIME_STEP);
  return wb_supervisor_node_get_velocity(slider)[0];
}

int main(int argc, char **argv) {
  ts_setup(argv[0]);

  slider = wb_supervisor_node_get_from_def("SLIDER");
  WbNodeRef world_info =
    wb_supervisor_field_get_mf_node(wb_supervisor_node_get_field(wb_supervisor_node_get_root(), "children"), 0);
  WbFieldRef contact_properties = wb_supervisor_node_get_field(world_info, "contactProperties");
  WbFieldRef first_material1 =
    wb_supervisor_node_get_field(wb_supervisor_field_get_mf_node(contact_properties, 0), "material1");
  WbFieldRef first_material2 =
    wb_supervisor_node_get_field(wb_supervisor_field_get_mf_node(contact_properties, 0), "material2");

  // "slider" has the material "a", no ContactProperties matches yet: the default friction stops it
  ts_assert_double_in_delta(push_and_measure_speed(), 0.0, 0.1, "The default friction should stop the slider.");

  // editing material2 creates a frictionless match
  wb_supervisor_field_set_sf_string(first_material2, "a");
  ts_assert_double_in_delta(push_and_measure_speed(), 1.0, 0.1, "A frictionless match (floor, a) should not slow the slider.");

  // the reversed ordering of the pair matches as well
  wb_supervisor_field_set_sf_string(first_material1, "a");
  wb_supervisor_field_set_sf_string(first_material2, "floor");
  ts_assert_double_in_delta(push_and_measure_speed(), 1.0, 0.1, "A frictionless match (a, floor) should not slow the slider.");

  // editing the materials away from the pair removes the match
  wb_supervisor_field_set_sf_string(first_material1, "unused");
  wb_supervisor_field_set_sf_string(first_material2, "unused");
  ts_assert_double_in_delta(push_and_measure_speed(), 0.0, 0.1, "Without a match the slider should be stopped by friction.");

  // adding a ContactProperties creates a match
  wb_supervisor_field_import_mf_node_from_string(
    contact_properties, -1, "ContactProperties { material1 \"a\" material2 \"floor\" coulombFriction [ 0 ] }");
  ts_assert_double_in_delta(push_and_measure_speed(), 1.0, 0.1, "An added frictionless ContactProperties should be used.");

  // the first match wins, also when it is inserted before the existing one
  wb_supervisor_field_import_mf_node_from_string(
    contact_properties, 0, "ContactProperties { material1 \"floor\" material2 \"a\" coulombFriction [ 1 ] }");
  ts_assert_double_in_delta(push_and_measure_speed(), 0.0, 0.1, "The first matching ContactProperties should win.");

  // removing the first one exposes the second one again
  wb_supervisor_field_remove_mf(contact_properties, 0);
  ts_assert_double_in_delta(push_and_measure_speed(), 1.0, 0.1, "The remaining frictionless ContactProperties should be used.");

  // removing every match restores the default friction
  wb_supervisor_field_remove_mf(contact_properties, 1);
  ts_assert_double_in_delta(push_and_measure_speed(), 0.0, 0.1, "Without a match the slider should be stopped by friction.");

  ts_send_success();
  return EXIT_SUCCESS;
}
