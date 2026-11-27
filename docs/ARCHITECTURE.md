# Webots Architecture

This document describes how the Webots source tree fits together: the processes involved, how a world is loaded, how one simulation step runs, and how controllers talk to the simulator. User documentation lives in `docs/guide` and `docs/reference`; developer how-tos (adding a node, an API function, a robot) live in the [GitHub wiki](https://github.com/cyberbotics/webots/wiki).

## 1. Big picture

Webots is one Qt application (the **simulator**) plus any number of **controller** processes, one per robot. The simulator owns the scene, physics and rendering; controllers only see robot devices through the controller API and exchange one request/answer packet with the simulator per control step.

```mermaid
flowchart LR
  subgraph SIM["webots (simulator process, src/webots)"]
    direction TB
    APP["WbApplication / WbGuiApplication<br/>app/, gui/"]
    WORLD["WbControlledWorld → WbSimulationWorld → WbWorld<br/>control/, engine/, nodes/utils/"]
    NODES["Node tree: WbNode / WbBaseNode / WbSolid / WbRobot / WbDevice…<br/>vrml/, nodes/"]
    PHYS["Physics: WbSimulationCluster, WbOdeContext<br/>engine/, ode/ → src/ode"]
    REND["Rendering: Wb* createWrenObjects()<br/>wren/ → src/wren (OpenGL)"]
    PLUG["Plugins: WbPhysicsPlugin, WbRadioPlugin<br/>plugins/"]
    STREAM["WbTcpServer: W3D / multimedia streaming<br/>gui/"]
    APP --> WORLD --> NODES
    NODES --> PHYS
    NODES --> REND
    WORLD --> PLUG
  end

  subgraph CTRL["controller process(es), one per robot"]
    direction TB
    LANG["Python (ctypes) · C++ · Java (SWIG) · MATLAB"]
    LIBC["libController (C)<br/>src/controller/c: robot.c, device files, scheduler.c"]
    LANG --> LIBC
  end

  LIBC <-- "binary packets<br/>local socket (ipc://) or TCP (tcp://)" --> WORLD
  LIBC <-. "camera/lidar/range-finder images<br/>shared memory" .-> NODES
  STREAM -- "WebSocket" --> WEB["Web client<br/>resources/web"]
```

| Area | Location | Role |
|---|---|---|
| Simulator | `src/webots/` | Qt C++ application; every class is prefixed `Wb` |
| Physics engine | `src/ode/` (fork of ODE), `include/ode` | Rigid bodies, joints, collisions |
| Renderer | `src/wren/`, `include/wren` | Webots' own OpenGL 3.3 scene-graph renderer, with a C API |
| Controller library | `src/controller/c` (+ `cpp`, `java`, `matlab`, `launcher`), `lib/controller/python` | API used by robot programs |
| Node definitions | `resources/nodes/*.wrl` | Field lists of every built-in node |
| PROTO models, samples | `projects/` | Robots, devices, objects, vehicles, sample worlds and controllers |
| Web client | `resources/web` | Browser view of streamed or exported simulations |

## 2. Simulator internals (`src/webots`)

```mermaid
flowchart TB
  app["app/ — WbApplication: load / reload / save world"]
  gui["gui/ — main window, WbWrenWindow (3D view), streaming servers"]
  scene_tree["scene_tree/ — field editor and node tree UI"]
  editor["editor/ — text editor for controllers and PROTO files"]
  user_commands["user_commands/ — undo/redo stack, add/remove/edit commands"]
  control["control/ — WbControlledWorld, WbController (controller processes)"]
  engine["engine/ — WbSimulationWorld (step loop), WbSimulationCluster (ODE step)"]
  vrml["vrml/ — tokenizer, parser, fields, WbNode, PROTO manager and template engine"]
  nodes["nodes/ — one class per node type; nodes/utils/ — WbWorld, node factory, utilities"]
  ode["ode/ — WbOdeContext, contacts, ODE helpers"]
  wren["wren/ — manipulators, light and coordinate-system gizmos, post-processing"]
  core["core/ — preferences, logs, files, downloads, project paths, JS template engine"]
  plugins["plugins/ — physics and radio plugin loaders"]

  gui --> app
  gui --> scene_tree
  gui --> editor
  scene_tree --> user_commands
  app --> control --> engine --> nodes
  nodes --> vrml
  engine --> ode
  engine --> plugins
  nodes --> ode
  nodes --> wren
  vrml --> core
```

### Node model

- `vrml/WbNode` is the generic node: a model name plus a list of `WbField`s (`WbSF*` / `WbMF*` values). It knows nothing about physics or graphics.
- `nodes/WbBaseNode` adds the lifecycle used by every concrete node:
  1. `preFinalize()`
  2. `createOdeObjects()` (physics side)
  3. `createWrenObjects()` (graphics side)
  4. `postFinalize()`
- Important branches of the hierarchy:
  - `WbSolid` (a `WbMatter`) owns an ODE body and geometries.
  - `WbRobot : WbSolid` owns devices and the link to a controller.
  - `WbDevice` is a mixin interface implemented by every sensor and actuator.
- `WbConcreteNodeFactory` (in `nodes/utils`) maps a model name to its C++ class. The field layout of each built-in node comes from `resources/nodes/<Node>.wrl`, read through `WbNodeModel`.
- **Adding a node:** the C++ class, its `.wrl` and its `docs/reference` page must change together.

## 3. World loading and the PROTO pipeline

PROTO files are parameterized node definitions. They can contain JavaScript template code, written between `%< >%` markers, that is evaluated with the PROTO's field values before the result is parsed as ordinary VRML.

```mermaid
sequenceDiagram
  autonumber
  participant App as WbApplication
  participant PM as WbProtoManager
  participant Net as WbDownloadManager / cache
  participant Tok as WbTokenizer + WbParser
  participant W as WbControlledWorld (WbWorld)
  participant Reader as WbNodeReader
  participant Fac as WbConcreteNodeFactory
  participant TE as WbProtoTemplateEngine (QJSEngine)

  App->>PM: retrieveExternProto(world.wbt)
  PM->>Net: fetch EXTERNPROTO urls (https://, webots://, local), recursively
  Net-->>PM: PROTO files in local cache
  PM-->>App: protoRetrievalCompleted → loadWorld()
  App->>Tok: tokenize + parseWorld() (syntax check)
  App->>W: new WbControlledWorld(tokenizer)
  W->>Reader: readNodes()
  loop every node in the file
    Reader->>Fac: createNode(modelName, tokenizer)
    alt built-in node
      Fac-->>Reader: new Wb<Node> with fields from resources/nodes/*.wrl
    else PROTO instance
      Fac->>PM: findModel(name) → WbProtoModel
      PM->>TE: generate(parameters) if the PROTO is a template
      TE-->>PM: plain VRML text
      PM-->>Fac: parse the generated body into node instances
    end
  end
  W->>W: root children finalize()
  Note over W: per node: preFinalize → createOdeObjects → createWrenObjects → postFinalize
```

Changing a templated PROTO field in the scene tree regenerates that PROTO instance and replaces its nodes.

## 4. The simulation step

The world is stepped from a `QTimer` in real-time or fast mode, or by the Step button. `WbControlledWorld::step()` first waits until every synchronized controller has sent its request for this step. It then runs the physics step in `WbSimulationWorld::step()` and sends the answers back.

```mermaid
flowchart TB
  T(["timer tick / Step button"]) --> CW
  subgraph CW["WbControlledWorld::step() — control/"]
    S1["start pending controllers"] --> S2{"all synchronized controllers<br/>sent their request?"}
    S2 -- no --> WAIT["return; retried on requestReceived<br/>(or timer paused for a missing extern controller)"]
  end
  S2 -- yes --> SW
  subgraph SW["WbSimulationWorld::step() — engine/"]
    P1["robots: processImmediateMessages()"] --> P2["top solids: prePhysicsStep()"]
    P2 --> P3["physics plugin step(), radio plugin"]
    P3 --> P4["WbSimulationCluster::step()<br/>dWorldStepAndSpaceCollide (src/ode)"]
    P4 --> P5["physics plugin stepEnd()"]
    P5 --> P6["top solids: postPhysicsStep()<br/>(copy ODE poses to nodes)"]
    P6 --> P7["increase simulation time,<br/>viewpoint follow"]
    P7 --> P8["robots: renderCameras()"]
  end
  SW --> DONE["complete step: send answers to controllers<br/>(waits for robot windows if needed)"]
  DONE --> R["main window repaints via WREN<br/>(rate-limited by WbGuiRefreshOracle)"]
```

## 5. Controller ↔ simulator protocol

Each robot whose `controller` field is not empty gets a `WbController` object. `WbController` either launches the controller program or waits for an extern controller (`controller "<extern>"`). It then listens on a `QLocalServer` named after the robot, or accepts a TCP connection for remote controllers. On the controller side, `robot.c` reads `WEBOTS_CONTROLLER_URL` (`ipc://<id>/<robot>` or `tcp://<host>:<port>/<robot>`). The `webots-controller` launcher (`src/controller/launcher`) sets that variable up for extern controllers.

```mermaid
sequenceDiagram
  autonumber
  participant U as User code (any language)
  participant L as libController<br/>robot.c · <device>.c · scheduler.c
  participant C as WbController
  participant R as WbRobot
  participant D as WbDevice subclass (e.g. WbGps)

  Note over L,C: connection via WEBOTS_CONTROLLER_URL
  R->>D: writeConfigure() for every device
  C-->>L: C_CONFIGURE packet (device list, names, initial state)
  loop each wb_robot_step(time_step)
    U->>L: wb_gps_enable(), wb_motor_set_position()… (buffered locally)
    U->>L: wb_robot_step()
    L->>C: request: robot + device write-requests (scheduler_send_request)
    C->>R: dispatchMessage(stream)
    R->>D: handleMessage(QDataStream&)
    Note over C,R: WbControlledWorld runs the physics step(s)<br/>until the requested time is reached
    R->>D: writeAnswer(WbDataStream&)
    C-->>L: answer: time, sensor values, events
    Note over L,D: large images go through shared memory, not the socket
    L-->>U: wb_robot_step returns, then wb_gps_get_values() reads the cache
  end
```

- Message codes shared by both sides are defined in `src/controller/c/messages.h`.
- The Supervisor API rides on the same packets. On the simulator side, `WbSupervisorUtilities` handles it. On the controller side, `supervisor.c` handles it.
- **Adding an API function or device field** therefore touches these files:
  - simulator: the `Wb<Device>` class and `resources/nodes/<Device>.wrl`
  - protocol: `messages.h`
  - controller: `src/controller/c/<device>.c` and `include/controller/c/webots/<device>.h`
  - bindings: the C++ wrapper, the Python wrapper, `controller.i` (Java) and the MATLAB functions
  - docs: `docs/reference`
  - tests: a test in `tests/api`

### Language bindings

```mermaid
flowchart LR
  C["libController<br/>C API — include/controller/c/webots"]
  CPP["libCppController<br/>src/controller/cpp + include/controller/cpp"]
  PY["Python package<br/>lib/controller/python/controller (ctypes)"]
  JAVA["Controller.jar<br/>SWIG: src/controller/java/controller.i"]
  ML["MATLAB<br/>generated by src/controller/matlab/mgenerate.py"]
  CPP --> C
  PY --> C
  JAVA --> C
  ML --> C
```

## 6. Rendering

- WREN (`src/wren`) is a standalone C++ renderer exposed through a C API (`include/wren`). It handles scene nodes, meshes, materials, shadows, post-processing, overlays and offscreen frame buffers.
- Each `WbBaseNode` subclass builds and updates its own WREN objects in `createWrenObjects()` and in its field-change slots. The simulator never issues raw OpenGL calls for scene content.
- The main 3D view is `gui/WbWrenWindow`. Camera-like devices (`WbAbstractCamera` subclasses) render offscreen in `renderCameras()` at the end of the step. They then hand the pixels to controllers through shared memory.
- `src/webots/wren/` holds editor-only visuals: translate/rotate/resize manipulators, light and coordinate-system representations, and post-processing effects.

## 7. Extension points

| Extension | Simulator side | Where users write it |
|---|---|---|
| Physics plugin | `plugins/WbPhysicsPlugin` — called before and after the ODE step | `<project>/plugins/physics/<name>/` (`WorldInfo.physics`) |
| Radio plugin | `plugins/WbRadioPlugin`, loaded by `WbRadio` (built-in `omnet` plugin) | — (not user-provided) |
| Robot window | HTML/JS page served to the GUI or browser; messages via `wb_robot_wwi_*` | `<project>/plugins/robot_windows/<name>/` |
| Remote-control plugin | Loaded by libController to drive a real robot | `<project>/plugins/remote_controls/<name>/` |
| Streaming | `gui/WbTcpServer` → `WbW3dStreamingServer` (scene updates) or `WbMultimediaStreamingServer` (video) | Web client in `resources/web` |

## 8. Tests

The simulation tests under `tests/` are themselves Webots worlds. In each one, a robot's controller asserts on API results with `tests/lib/ts_*`. The `test_suite_supervisor` in `tests/default` runs the worlds one after another (`tests/test_suite.py`). Static checks such as formatting, licenses and PROTO validity live in `tests/sources`. See `tests/README.md` and `CLAUDE.md` for the commands.
