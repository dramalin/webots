// Description: Test that the EXTERNPROTO declarations of a world file are not served stale after the file is edited and the
//              world is reloaded. The controller rewrites the declaration to point to another PROTO with a different default
//              size, reloads the world and checks the size of the node, then restores the world file.

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <webots/robot.h>
#include <webots/supervisor.h>

#include "../../../lib/ts_assertion.h"
#include "../../../lib/ts_utils.h"

#define TIME_STEP 32
#define MARKER_FILENAME "proto_extern_reload_marker"

static char *read_world_file() {
  const char *path = wb_robot_get_world_path();
  FILE *file = fopen(path, "rb");
  ts_assert_boolean_not_equal(file == NULL, "Cannot read the world file '%s'.", path);
  fseek(file, 0, SEEK_END);
  const long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  char *content = calloc(size + 1, 1);
  const size_t read_size = fread(content, 1, size, file);
  fclose(file);
  ts_assert_boolean_equal(read_size == (size_t)size, "Cannot read the whole world file '%s'.", path);
  return content;
}

static bool world_file_contains(const char *text) {
  char *content = read_world_file();
  const bool isFound = strstr(content, text) != NULL;
  free(content);
  return isFound;
}

static void replace_in_world_file(const char *from, const char *to) {
  const char *path = wb_robot_get_world_path();
  char *content = read_world_file();
  char *occurrence = strstr(content, from);
  if (occurrence == NULL) {
    free(content);
    return;
  }
  FILE *file = fopen(path, "wb");
  ts_assert_boolean_not_equal(file == NULL, "Cannot write the world file '%s'.", path);
  fwrite(content, 1, occurrence - content, file);
  fputs(to, file);
  fputs(occurrence + strlen(from), file);
  fclose(file);
  free(content);
}

static double get_box_size() {
  WbNodeRef box = wb_supervisor_node_get_from_def("BOX");
  WbFieldRef size = wb_supervisor_node_get_field(box, "size");
  return wb_supervisor_field_get_sf_vec3f(size)[0];
}

int main(int argc, char *argv[]) {
  ts_setup(argv[0]);

  const char *alpha = "extern_reload_a/";
  const char *beta = "extern_reload_beta/";

  // a marker left by an interrupted run is stale when the world file was restored in the meantime
  const bool isReloaded = access(MARKER_FILENAME, F_OK) == 0 && world_file_contains(beta);
  if (!isReloaded) {
    unlink(MARKER_FILENAME);
    replace_in_world_file(beta, alpha);  // recover from an interrupted previous run
    wb_robot_step(TIME_STEP);
    ts_assert_double_in_delta(get_box_size(), 1.0, 1e-9, "The box declared in the first PROTO should have a size of 1.");
    FILE *marker = fopen(MARKER_FILENAME, "w");
    ts_assert_boolean_not_equal(marker == NULL, "Cannot create the marker file.");
    fclose(marker);
    replace_in_world_file(alpha, beta);
    wb_supervisor_world_reload();
    wb_robot_step(TIME_STEP);
  } else {
    wb_robot_step(TIME_STEP);
    const double size = get_box_size();
    unlink(MARKER_FILENAME);
    replace_in_world_file(beta, alpha);
    ts_assert_double_in_delta(size, 2.0, 1e-9, "After editing the world file the box should use the second PROTO (size 2).");
    ts_send_success();
  }
  return EXIT_SUCCESS;
}
