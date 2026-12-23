# Baseline Architecture
![lesson_7_baseline_architecture](../attachments/images/lesson_7_baseline_architecture.drawio.png)

# Sharing Devices and Refactor Container files

refactor .env and compose files - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/01c5d7d543f54ff568f7e23d6c561811bef3944f)

add camera libraries to Dockerfile and entrypoints. Add init to compose.yml for protect from zombie processes - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/6c1fbd7264126871dacc62212e77fe4f502feb23) 

## check:
create container in terminal 1:
```bash
ros2 run rclcpp_components component_container     --ros-args -r __node:=camera_container
```
run camera node in terminal 2:
```bash
ros2 component load \
    /camera_container \
    camera_ros \
    camera::CameraNode \
    --node-name camera \
    -p camera:=0 \
    -p width:=640 \
    -p height:=480 \
    -p format:=RGB888
```

also you can start foxglove server, open Image pannel and see the camera stream.
___
### NCNN model
on dev machine in any python project terminal with installed `ultralytics` package:
```bash
yolo export model=yolo26n.pt format=ncnn imgsz=320
```
check model:
```bash
yolo predict model=yolo26n_ncnn_model source=sample.jpg
```
then just copy motel to target folder.

add ncnn building from sources - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/1381f7e751e5959fd07ab502e4dfbe5a2c498cd7) 
and rebuild the container.

check model in container:
```bash
cat assets/cv_models/yolo26n_ncnn_model/
cat assets/cv_models/yolo26n_ncnn_model/metadata.yaml
head assets/cv_models/yolo26n_ncnn_model/model.ncnn.param
tail assets/cv_models/yolo26n_ncnn_model/model.ncnn.param
```

# Itreration 0
## CameraDriver
Use `camera-ros` as camera driver - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/4b0050c6aec0f9c65a6779d0bdf487307087876d)

run:
```bash
ros2 launch cv_system_bringup cv_system_bringup.launch.py
```

check FPS:
```bash
ros2 topic hz /cv/camera_01/image_raw 
```
check Bandwidth:
```bash
ros2 topic bw /cv/camera_01/image_raw
```

find the process:
```bash
pgrep -af camera_node
```

use PID:
```bash
ps -p PID -o pid,pcpu,rss,nlwp,comm
```

## CameraDriver baseline

| Parameter | Value |
|---|---|
| camera_ros version| 0.7.0 |
| ROS encoding | bgr8 |
| libcamera pixel format | RGB888 |
| imgsz | 640x480 |
| FPS | 10 |
| Bandwidth, MB/s | 9.3 |
| CPU usage, % | 13.9 |
| RSS, MiB | 138656 |
| threads | 26 |
| Publisher QoS | `RELIABLE`<br>`KEEP_LAST (1)`<br>`VOLATILE`|

# Object Detector baseline - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/359449f9008a73caecf5aa194ca0de6505e8378d)

run the system:
```bash
ros2 launch cv_system_bringup cv_system_bringup.launch.py
```

check FPS:
```bash
ros2 topic hz /cv/object_detector/result
```
find the process:
```bash
pgrep -af object_detector
```
explore:
```bash
ps -p PID -o pid,pcpu,rss,pss,nlwp,comm
```
## ObjectDetector baseline

Model: YOLO26n NCNN
Input size: 320x320
NCNN threads: 1
Executor: SingleThreadedExecutor

| Metric | Measurement 1| Measurement 2| Measurement 3 |
|---|---|---|---|
| Model loading time, ms | 58.15 | 66.48 | 67.28 |
| NCNN threads| 1 | 2 | 3 |
| Camera FPS | 10 | 10 | 10 |
| Detector FPS | 5.2 | 7.5 | 5.8 |
| Preprocessing, ms | 2.3 | 2.3 | 2.41 |
| Inference, ms | 185 | 122 | 121 |
| Postprocessing, ms | 1.25 | 1.25 | 1.23 |
| Callback, ms | 189 | 125 | 123 |
| Detector CPU, % | 100 | 173 | 191 |
| Detector RSS, KiB | 156176 | 157684 | 156088 |
| Detector PSS, KiB | 123892 | 127381 | 125781 |
| Process threads | 1 | 1 | 1 |
| Failed frames | 0 | 0 | 0 |


## Visualiser baseline - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/4713066b2ce6d4e79e1792b998b5311ac6a944fb) 
add `yaml_cpp_vendor` to `apt install` command in Dockerfile and rebuild - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/3a9854bafc70ae44cfb6061f9a95a787d4b943c8)

As we can see, the `visualiser` receives detection results and images in two separate messages. However, they may not arrive simultaneously, nor necessarily in the same sequence. Therefore, we need to match each image with its corresponding detection results. In the `mk_detection_msg` method of the `ObjectDetector` class, we already copy the header from the image into the header of the message containing the detection results:
```cpp
output.header = image.header;
```
Now we can easily synchronize messages based on one simple rule: their headers must be identical. To do this, we need to modify the subscription method by using `message_filters`.
.hpp:
```cpp
using SyncPolicy = message_filters::sync_policies::ExactTime<
    Image,
    DetectionArray>;
using Synchronizer = message_filters::Synchronizer<SyncPolicy>;

message_filters::Subscriber<Image> image_sub_;
message_filters::Subscriber<DetectionArray> detection_sub_;
std::unique_ptr<Synchronizer> synchronizer_;
```
in class constructor:
```cpp
image_sub_.subscribe(
        this,
        "image_raw",
        robot_qos::image_raw_qos()
    );

    detection_sub_.subscribe(
        this,
        "detection result",
        robot_qos::detection_result_qos()
    );

    synchronizer_ = std::make_unique<Synchronizer>(
        SyncPolicy(
            static_cast<std::uint32_t>(
                params.sync_queue_size
            )
        ),
        image_sub_,
        detection_sub_
    );
```


set in object detetor cofig file:
```yaml
    num_threads: 2
```
check `sync_queue_size`:
| Queue size | Visualiser FPS | PSS, KiB | CPU, % |
|---:|---:|---:|---|
| 1 | 1.1 | 82913 | 7.5 |
| 2 | 1.1 | 82161 | 8.1 |
| 4 | 4.5 | 86149 | 14.0 |
| 8 | 4.5 | 84922 | 12.0 |
| 16 | 4.8 | 84485 | 12.1 |
| 32 | 4.5 | 84308 | 12.2 |

set `sync_queue_size` to 4 in detection visualiser config file

check bandwitch:
| JPEG quality | Bandwidth, kB/s | Encoding, ms |
|---:|---:|---:|
| 50 | 125.5 | 4.2 |
| 80 | 250 | 4.64 |
| 95 | 640 | 6.42 |

set `jpeg_quality` to 80 in detection visualiser config file

## ProcessManager baseline 
add ProcessState message to system interfaces - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/12aa7e64bf8f14f4070191c4112bdfd65d59f86e)

Modification of the baseline: refactoring `CVState Manager` into an independant and reusable `ProcessManager` component  integrated via a simple `ArmingState Adapter`. This will enable us to run any sub-processes within the system in the future.

![lesson_7_baseline_architecture_v2](../attachments/images/lesson_7_baseline_architecture_v2.drawio.png)

Currently, The ProcessManager is not tied to any specific system. It simply subscribes to a `trigger` topic with the message type `std_msgs/msh/Bool`: if a `true` message is recived, it launches a child process, while a `false` msg stops it. For each system a separate configuration file must be provided, in which a unique `node_name` in a launch file for the corresponding `ProcessManager` instance is specified followinf a wildcard character.

**example**:
use [sleep_manager.yaml](../../ros2-ws/src/lessons/lesson_07/process_manager/config/sleep_manager.yaml) as config file.

The name of the node, `sleep_manager`, is specified here. This means that for this configuration to apply, the node must have the exact same name, in any namespace.

Loockup the `ProcessManager's` [launch file ](../../ros2-ws/src/lessons/lesson_07/process_manager/launch/process_manager.launch.py):

The `shutdown_grace_sec` parameter configures the graceful shutdown of the `ProcessManager` process itself; this means its value must be greater than the `SIGTERM` timeout value of the child process.

terminal 1:
```bash
ros2 launch process_manager process_manager.launch.py \ 
    namespace:=test \ 
    node_name:=sleep_manager \  # the same name as in correspond config file
    params_file:=/ros2-ws/src/lessons/lesson_07/process_manager/config/sleep_manager.yaml
```

terminal 2:
```bash
ros2 topic pub -r 5 /test/sleep_manager/trigger std_msgs/msg/Bool "{data: true}"
```

use 
```bash
ros2 topic echo /test/sleep_manager/process_state
```
or `raw messages pannel` in foxglove to see `ProcessState` message.

check PID from it:
```bash
ps -p PID -o pid,ppid,pgid,stat,args
```

expected result is like:
```bash
    PID    PPID    PGID STAT COMMAND
  28177   28099   28177 S    /usr/bin/sleep 3600
```

## ArmingStateAdapter
launch robot bringup:
```bash
ros2 launch robot_bringup robot.launch.py
```

run the adapter:
```bash
ros2 run arming_state_adapter arming_state_adapter --ros-args \
    -r arming_state:=/robot_01/system/state/arming_state \
    -r trigger:=/test/arming_state_manager/trigger
```

launch process manager with another `node_name` with [own config file](../../ros2-ws/src/lessons/lesson_07/process_manager/config/arming_state.yaml)
```bash
ros2 launch process_manager process_manager.launch.py \
    namespace:=test \
    node_name:=arming_state_manager \
    params_file:=/ros2-ws/src/lessons/lesson_07/process_manager/config/arming_state.yaml 
```

Observe the result in `Foxglove` via `/cv/visualiser/processed_image` topic in `Image` panel, `TopicGraph`, `RawMsgs` pannels.

Now, when the system is armed, our process manager launches the `cv system` process group, and when it is disarmed, it terminates that group. Furthermore, if the "arming state manager" is not running, the "arming state adapter" will publish a `trigger` value of `false`.

baseline source code - [here](https://github.com/SeregaCodit/ros2-practical/releases/tag/lesson-07-baseline)

## Benchmark
install:
```bash
sudo apt install sysstat
```

```bash
cd scripts
```
```bash
chmod +x benchmark.sh
```


Now let`s get benchmark of the whole running system:
```bash
ros2 launch robot_bringup robot.launch.py
```
arm the system by button, and get around 15 seconds for warmup. Then start the test:
```bash
./benchmark.sh 60 /robot_01/subsystem/cv
```


| Callback Threads | NCNN threads | FPS detector | FPS visualiser | Average CPU usage | CPU temp (start) | CPU temp (end) | Total PSS (start) | Total PSS (end) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| 1 | 1 | 5.08 | 4.58 | 48.51 | 53.56 | 57.45 | 3292.66 | 3293.32 |
| 1 | 2 | 5.86 | 4.81 | 66.42 | 57.94 | 59.89 | 3334.52 | 3312.8 |
| 1 | 3 | 5.43 | 4.7 | 68.83 | 57.45 | 60.37 | 3290.17 | 3292.35 |
| 1 | 4 | 4.95 | 4.28 | 79.59 | 59.4 | 62.81 | 3300.09 | 3303.3 |

# Executors
We can and should increase the FPS. Currently, `ObjectDetector` cannot keep up with processing all the frames coming from the camera driver. At the moment, `ObjectDetector` operates in single-threaded mode, which means all callbacks are executed sequentially. Let’s try executing the inference callback using multiple threads.
change `SingleThreadExecutor` (default executor when we call `rclcpp::spin(node);`) to `MultiThreadedExecutor` - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/130427f037b716857cde9e4fe9295856398b77d4)

run benchmark with `STE`:
```bash
========================================
          CV BENCHMARK REPORT
========================================
Duration:                60s
ObjectDetector:          6.23 FPS
Visualiser:              4.01 FPS
Average CPU usage:       66.67%
CPU temp (start):        57.94 °C
CPU temp (end):          59.40 °C
Total PSS (start):       4133.68 MiB
Total PSS (end):         4129.63 MiB
========================================
```
With `MTE`:
```bash
========================================
          CV BENCHMARK REPORT
========================================
Duration:                60s
ObjectDetector:          6.22 FPS
Visualiser:              4.11 FPS
Average CPU usage:       71.18%
CPU temp (start):        57.45 °C
CPU temp (end):          60.37 °C
Total PSS (start):       4136.56 MiB
Total PSS (end):         4138.15 MiB
========================================
```

As we can see, we are merely causing the processor to heat up more and work harder, without gaining any increase in FPS. Therefore, all callbacks within a node are executed within a single group with a `MutuallyExclusive` policy. All callbacks in this group are executed sequentially—regardless of the number of threads in the `MultiThreadedExecutor`.
### SingleThreadedExecutor

**Thread 1**
```text
[   Inference 1   ] [   Callback B    ] [   Inference 2   ]
----------------------------------------------------------> Час
```
*all callbacks of this executor are executing in one thread.*

---

### MultiThreadedExecutor + default group

```text
T1 | [       Inference 1       ] [ . . . . . . . . . . . ]
T2 | [ . . . . . . . . . . . . ] [      Inference 2      ]
T3 | [ . . . . . . . . . . . Idle  . . . . . . . . . . . ]
```
*Various executor threads are available, but callbacks within the same MutuallyExclusive group do not overlap*


### MultiThreadedExecutor + Reentrant group

```text
T1 | [        Frame 1        ] . . . . [    Frame 4    ]
T2 | . . . . . [           Frame 2           ] . . . . .
T3 | . . . . . . . . . . . [          Frame 3          ]
-------------------------------------------------------->
```

*Multiple frames can be processed simultaneously. Completion does not necessarily occur in the order of arrival.*

### WOW oO
We attempted to implement concurrent processing of multiple frames in ObjectDetector using ROS 2, utilizing a `MultiThreadedExecutor`, a `ReentrantCallbackGroup`, and an `std::counting_semaphore` to limit the number of simultaneous NCNN inferences. The goal was to increase the FPS and reduce end-to-end latency.

Experiments revealed that, despite the use of different executor threads, subscription callback invocations are executed sequentially (peak=1). An analysis of the `rclcpp` source code in ROS 2 Lyrical uncovered an internal `std::recursive_mutex` within `AnySubscriptionCallback::dispatch()`, which serializes the execution of a single subscription callback—even when a Reentrant Callback Group is used.

```bash
grep -n -C 5 'callback_lock' \
    /opt/ros/lyrical/include/rclcpp/rclcpp/any_subscription_callback.hpp
479-  }
480-
481-  /// Disable the callback from being called during dispatch.
482-  void disable()
483-  {
484:    std::unique_lock<std::recursive_mutex> callback_lock(callback_mutex_);
485-    callback_disabled_.store(true);
486-  }
487-
488-  /// Enable the callback to be called during dispatch.
489-  void enable()
490-  {
491:    std::unique_lock<std::recursive_mutex> callback_lock(callback_mutex_);
492-    callback_disabled_.store(false);
493-  }
494-
495-  std::unique_ptr<ROSMessageType, ROSMessageTypeDeleter>
496-  create_ros_unique_ptr_from_ros_shared_ptr_message(
--
560-    void>::type
561-  dispatch(
562-    std::shared_ptr<ROSMessageType> message,
563-    const rclcpp::MessageInfo & message_info)
564-  {
565:    std::unique_lock<std::recursive_mutex> callback_lock(callback_mutex_);
566-    if (callback_disabled_.load()) {
567-      return;
568-    }
569-    TRACETOOLS_TRACEPOINT(callback_start, static_cast<const void *>(this), false);
570-    // Check if the variant is "unset", throw if it is.
--
664-  void
665-  dispatch(
666-    std::shared_ptr<const rclcpp::SerializedMessage> serialized_message,
667-    const rclcpp::MessageInfo & message_info)
668-  {
669:    std::unique_lock<std::recursive_mutex> callback_lock(callback_mutex_);
670-    if (callback_disabled_.load()) {
671-      return;
672-    }
673-    TRACETOOLS_TRACEPOINT(callback_start, static_cast<const void *>(this), false);
674-    // Check if the variant is "unset", throw if it is.
--
747-  void
748-  dispatch_intra_process(
749-    std::shared_ptr<const SubscribedType> message,
750-    const rclcpp::MessageInfo & message_info)
751-  {
752:    std::unique_lock<std::recursive_mutex> callback_lock(callback_mutex_);
753-    if (callback_disabled_.load()) {
754-      return;
755-    }
756-    TRACETOOLS_TRACEPOINT(callback_start, static_cast<const void *>(this), true);
757-    // Check if the variant is "unset", throw if it is.
--
881-  void
882-  dispatch_intra_process(
883-    std::unique_ptr<SubscribedType, SubscribedTypeDeleter> message,
884-    const rclcpp::MessageInfo & message_info)
885-  {
886:    std::unique_lock<std::recursive_mutex> callback_lock(callback_mutex_);
887-    if (callback_disabled_.load()) {
888-      return;
889-    }
890-    TRACETOOLS_TRACEPOINT(callback_start, static_cast<const void *>(this), true);
891-    // Check if the variant is "unset", throw if it is.
```

**So, we cannot use the same callback concurrently, but we can create our own thread pool. Separate callbacks in `Reentrant` group and in separate `MutuallyExclusive` groups will be executed concurently**

Executor-Driven inference implementation tag - [here](https://github.com/SeregaCodit/ros2-practical/releases/tag/lesson07-executor-inference)

## Dedicated inference - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/fd8ee4ded3e7aea8b8e81a7df728449b1b72d457)


| Callback Threads | NCNN threads | FPS detector | FPS visualiser | Average CPU usage | CPU temp (start) | CPU temp (end) | Total PSS (start) | Total PSS (end) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| 1 | 1 | 5.02 | 3.54 | 51.02 | 55.99 | 60.37 | 3819.27 | 3825.94 |
| 1 | 2 | 5.58 | 4.63 | 59.46 | 61.84 | 63.3 | 3668.05 | 3673.08 |
| 1 | 3 | 6.13 | 4.16 | 66.55 | 61.35 | 64.76 | 3681 | 3677.96 |
| 1 | 4 | 5.8 | 4.74 | 69.25 | 63.78 | 64.27 | 3689.86 | 3691.03 |
| 2 | 1 | 5.89 | 4.86 | 59.94 | 64.76 | 64.76 | 3694 | 3700 |
| 2 | 2 | 5.93 | 4.89 | 68.01 | 62.81 | 66.22 | 3700 | 3703 |
| 2 | 3 | 6.1 | 4.35 | 71.16 | 63.78 | 66.7 | 3707 | 3711 |
| 2 | 4 | 5.85 | 4.72 | 71.08 | 64.76 | 64.76 | 3716 | 3723 |
| 3 | 1 | 6.62 | 4.59 | 71.19 | 66.22 | 68.17 | 3733 | 3734 |
| 3 | 2 | 6.57 | 4.32 | 74.84 | 63.3 | 65.73 | 3737 | 3714 |
| 3 | 3 | 5.87 | 4.76 | 68.16 | 63.78 | 64.27 | 3725 | 3734 |
| 3 | 4 | 5.75 | 4.68 | 72.96 | 62.81 | 66.22 | 3748 | 3751 |
| 4 | 1 | 6.23 | 4.35 | 66.49 | 65.24 | 66.7 | 3771 | 3770 |
| 4 | 2 | 6.62 | 4.4 | 72.8 | 64.24 | 67.68 | 3778 | 3783 |
| 4 | 3 | 5.71 | 4.79 | 66.95 | 64.27 | 65.24 | 3780 | 3787 |
| 4 | 4 | 5.66 | 4.52 | 72.29 | 65.24 | 65.73 | 3955 | 3767 |

### conclusion:
Based on benchmark results for 16 configurations—evaluated while running the full system via `robot_bringup`—concurrent inference yielded a 31.9% performance boost for the `ObjectDetector`, increasing throughput from 5.02 to 6.62 FPS. Further increasing the number of inference workers and NCNN threads did not result in proportional performance gains; instead, it increased the CPU load.

The configuration with `inference_workers: 2` and `num_threads: 1` was identified as the most balanced, delivering 5.89 FPS for the `ObjectDetector` and 4.86 FPS for the `Visualiser`, with a total CPU load of 59.94%.

It has been found that increasing the performance of the ObjectDetector does not guarantee a corresponding increase in the performance of the Visualiser. This underscores the need for further optimization of message synchronization, chronological ordering of results, and inter-domain communication.

The introduction of multithreading brought about another challenge: ordering the frames in the "visualizer" according to their chronology. When using sequential inference without parallel execution, frames arrive in chronological order; however, the use of parallelism no longer guarantees this. Therefore, it is necessary to match each image with its corresponding detection result and ensure the chronological sequence of the video output.

### Camera timeline (Out-of-order results)

```text
Camera   | [ F1 ] . . . [ F2 ] . . . [ F3 ] . . . [ F4 ] . .
Worker 1 | [      F1 — inference     ] . . . . . . . . . . .
Worker 2 | . . . . . . . [    F2   ] . [      F3      ] . .
Results  | . . . . . . . . . . . [F2] [F1] . . . . . . [F3]
----------------------------------------------------------->
                                  \______/
                                Out of order
```

> **Schematic example:** F2 completes before F1, even though the camera received F1 first.


| Strategy | Latency | Frame Drop | Ordering |
| :--- | :--- | :--- | :--- |
| **Arrival order** | Low | Depends on synchronizer | Not guaranteed |
| **Latest wins** | Low | Old frames may be dropped | Monotonic |
| **Bounded reorder** | Additional wait time | Fewer drops | Monotonic |
| **Strict ordering** | Potentially high | Minimal if no frames are lost | Strict |

Implement **latest wins** startegey - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/75c51ab0dcf65746a911525eda2dafc869ff094a)

now we can guaranteee that frames will once again be published in chronological order.

# Composition

Now, our `cv_system` manager launches and executes the entire group of processes. Launching a group of processes—starting each individual process and then executing it—is a time-consuming task. If our nodes are semantically related, we might prefer to run them within a single process, sharing an address space and utilizing intra-process communication. This allows us to optimize message traffic and reduce serialization overhead.

## Components
![lesson_7_baseline_architecture_v3](../attachments/images/lesson_7_baseline_architecture_v3.drawio.png)
**Composable node** — a node that can be instantiated inside an already running process via component registration and dynamic loading.

| Property | Standalone node | Composable node |
| :--- | :--- | :--- |
| **`main()`** | Own | Owned by container |
| **Executor** | Own | Owned by container |
| **PID** | Own | Shared |
| **Address space** | Own | Shared |
| **Dynamic loading** | No | Yes |
| **Intra-process communication** | Between nodes in the same process | Available |
| **Crash isolation** | Better | Worse |

Register ObjectDetector as component - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/8d3b2fd18003c4d8da8a1f4bea3112f169e81514)

```bash
source install/setup.bash
```
Check:
```bash
ros2 pkg executables object_detector
```
> object_detector object_detector
```bash
ros2 component types
```
><pre>object_detector<br>    object_detector::ObjectDetector<br>...</pre>

after registering `visualiser` as component check:
```bash
ros2 component types
```
expected:
> <pre>camera_ros<br>  camera::CameraNode<br>object_detector<br> object_detector::ObjectDetector<br>visualiser<br>  visualiser::DetectionVisualiser<br>...</pre>

launch 
```bash
ros2 launch cv_system_bringup cv_system_bringup.launch.py
```

use the button to start the `cv_system` or use
```bash
ros2 topic pub --once \
    /robot_01/interfaces/adapters/button/long_press \
    std_msgs/msg/Bool "{data: true}"
```
to run and stop it

**The system's behavior will not chage as a result of this refactoring**

## Component Container

| Configuration | Arguments |
| :--- | :--- |
| **SingleThreadedExecutor** | `--executor-type single-threaded` |
| **MultiThreadedExecutor** | `--executor-type multi-threaded` |
| **EventsCBGExecutor** | `--executor-type events-cbg` |
| **Dedicated executor per component** | `--isolated` |

run:
```bash
ros2 run rclcpp_components component_container \
    --executor-type multi-threaded \
    --ros-args \
    -r __node:=cv_container \
    -r __ns:=/test/cv \
    -p thread_num:=4
```
other teminal:
```bash
ros2 node list
ros2 component list
ros2 service list -t | grep /test/cv
```

```bash
ros2 service list -t --include-hidden-services | grep '/_container/'
```

expected:

> /test/cv/cv_container/_container/list_nodes [composition_interfaces/srv/ListNodes]
> /test/cv/cv_container/_container/load_node [composition_interfaces/srv/LoadNode]
> /test/cv/cv_container/_container/unload_node [composition_interfaces/srv/UnloadNode]

```bash
ros2 interface show composition_interfaces/srv/LoadNode
```
```bash
ros2 interface show composition_interfaces/srv/UnloadNode
```
```bash
ros2 interface show composition_interfaces/srv/ListNodes
```

### Dynamic loading
```bash
ros2 component load \
    /test/cv/cv_container \
    camera_ros \
    camera::CameraNode \
    --node-name camera_01 \
    --node-namespace /cv \
    -e use_intra_process_comms:=false
```

```bash
ros2 component list
ros2 node list
```

```bash
/test/cv/cv_container
#ID   node-name 
  1  /cv/camera_01
```

```bash
#                                           id
ros2 component unload /test/cv/cv_container 1
```

run:
```bash
ros2 launch cv_system_bringup cv_components.launch.py
```
 other terminal:
 ```bash
 ros2 component list
 ```
unload `object_detector`
```bash
ros2 component unload /cv/cv_container 2
```

So now we have few config files:

* [container_manager_params.yaml](../../ros2-ws/src/lessons/lesson_07/container_manager/config/container_manager_params.yaml)   - defines the build-time parameter schema, including parameter names, types, default values, read-only restrictions, and basic validation rules. This is a package-specific parameter schema used by generate_parameter_library.

If you modify this file, you must rebuild the package.
* [container_manager.yaml](../../ros2-ws/src/lessons/lesson_07/container_manager/config/container_manager.yaml) - defines the runtime parameter configuration for a specific node instance. Multiple configuration files can be used for different node instances, node names, namespaces, and deployment scenarios.

    Values provided by this file override the default values defined in the `parameter schema` (`container_manager_params.yaml`) but must comply with its types and validation rules.

    Changes to this file do not require recompilation, but the manager node must be restarted. The updated configuration file must be available at the path used by the launch file.

    **The node's fully qualified name (`FQN`) must match the `node selector` in the parameter file. Wildcard selectors are supported.**

    **The `container_name` parameter must match the fully qualified name (`FQN`) of the target component container.**

    In the following example, the container's `FQN` is `/test/cv_test_container`:
    ```bash
    ros2 run rclcpp_components component_container \
        --executor-type multi-threaded \
        --ros-args \
        -r __node:=cv_test_container \
        -r __ns:=/test \
        -p thread_num:=4
    ```
* [cv_components.manifest.yaml](../../ros2-ws/src/lessons/lesson_07/container_manager/config/cv_components.manifest.yaml) - defines the component inventory and deployment specifications, including component packages, plugins, node names, namespaces, parameter files, remapping rules, and intra-process communication settings.

Multiple manifest files can be used to define different component inventories and deployment configurations. The required manifest is selected through the manifest_file parameter.

The manifest is parsed during manager initialization. Changes to the manifest require restarting the manager node.

**The `namespaces` of the component container and the manager node are not automatically inherited by the loaded components. Each component's namespace is explicitly defined by its `node_namespace` field in the manifest.**

### Summary Classification of Configurations

| **Characteristic** | **Parameter schema** | **Runtime config** | **Component manifest** |
|---|---|---|---|
| **File** | `container_manager_params.yaml` | `container_manager.yaml` | `cv_components.manifest.yaml` |
| **Level** | Build-time | Startup-time | Startup-time |
| **Format** | `generate_parameter_library` | ROS 2 parameters | Custom YAML |
| **Defines parameter types** | Yes | No | No |
| **Defines defaults** | Yes | No | No |
| **Overrides defaults** | No | Yes | No |
| **Defines component composition** | No | Indirectly | Yes |
| **Requires recompilation** | Yes | No | No |
| **Requires manager restart** | Yes | Yes | Yes |
| **Supports alternative configs without rebuild** | No | Yes | Yes |

### Key Architectural Takeaways
* **Parameter schema changes** (`container_manager_params.yaml`). Require a full package rebuild because they generate C++/Python code at compile time.
* **Startup configuration changes** (`container_manager.yaml` and `cv_components.manifest.yaml`). Applied dynamically upon node startup, allowing behavior and loaded component sets to be modified without recompilation.
* **Process restart**. All three configuration types require restarting `container_manager` to take effect (unless a dedicated dynamic parameter reloading mechanism is implemented at runtime).


Try the container manager:
```bash
ros2 launch container_manager container_manager.launch.py namespace:=/tst_cm
```

in other terminal run:
```bash
ros2 run rclcpp_components component_container \
    --executor-type multi-threaded \
    --ros-args \
    -r __node:=cv_test_container \
    -r __ns:=/test \
    -p thread_num:=4
```

trigger the component_manager:
```bash
ros2 topic pub -r 5 /tst_cm/container_manager/trigger std_msgs/msg/Bool "{data: true}"
```

explore ros-grapt and `/tst_cm/container_manager/state` topic.

make cv_managed_container launch file with his own parameter files - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/995b38966f986914a4e5c279ab766600717c59d6)

now we can:
```bash
ros2 launch container_manager cv_managed_container.launch.py 
```
and trigge the manager:
```bash
ros2 topic pub -r 5 /cv/container_manager/trigger std_msgs/msg/Bool "{data: true}"
```

add `container_manager` and `component_container` to `robot bringup` launch file: [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/b4c6d8c2c9643f23f17aa01ebc6f533d5bac13ef)
now we can just run:
```bash
ros2 launch robot_bringup robot.launch.py
```
to run wit process backend. Equal command:
```bash
ros2 launch robot_bringup robot.launch.py cv_manager_type:=process
```
or to run with managed container backend
```bash
ros2 launch robot_bringup robot.launch.py cv_manager_type:=container
```
### managed_container intermediate benchmark 
**The measurements were taken on a different day using the "Process Manager,"** so the test results cannot be compared with one another. We will perform final testing of all configurations at the very end.

| Callback Threads | NCNN threads | FPS detector | FPS visualiser | Average CPU usage | CPU temp (start) | CPU temp (end) | Total PSS (start) | Total PSS (end) |
|---|---|---|---|---|---|---|---|---|
| 1 | 1 | 4.95 | 4.95 | 57.88 | 61.84 | 62.32 | 4519 | 4483 |
| 1 | 2 | 6.43 | 6.43 | 79.21 | 60.37 | 66.7 | 4661 | 4507 |
| 1 | 3 | 6.01 | 6 | 77.62 | 61.35 | 66.22 | 4526 | 4525 |
| 1 | 4 | 5.73 | 5.72 | 78.58 | 61.35 | 64.76 | 4541 | 4545 |
| 2 | 1 | 6.49 | 6.28 | 87.85 | 62.32 | 67.68 | 4573 | 4571 |
| 2 | 2 | 6.33 | 5.73 | 95.88 | 66.22 | 71.09 | 4561 | 4577 |
| 2 | 3 | 6.05 | 5.97 | 89.64 | 64.27 | 67.68 | 4566 | 4573 |
| 2 | 4 | 5.92 | 5.84 | 89.68 | 66.22 | 69.63 | 4583 | 4547 |
| 3 | 1 | 6.51 | 5.51 | 97.91 | 67.19 | 70.6 | 4567 | 4584 |
| 3 | 2 | 5.99 | 5.32 | 97.61 | 63.78 | 68.17 | 4598 | 4607 |
| 3 | 3 | 5.39 | 4.92 | 97.21 | 68.17 | 67.19 | 4600 | 4609 |
| 3 | 4 | 5.13 | 4.59 | 97.43 | 64.76 | 67.68 | 4621 | 4421 |
| 4 | 1 | 5.27 | 3.31 | 99.79 | 62.32 | 63.3 | 4648 | 4628 |
| 4 | 2 | 4.97 | 3.78 | 99.44 | 61.84 | 61.35 | 4630 | 4642 |
| 4 | 3 | 4.85 | 3.79 | 98.99 | 60.37 | 63.3 | 4649 | 4657 |
| 4 | 4 | 4.61 | 3.59 | 98.83 | 59.4 | 59.89 | 4654 | 4656 |


As we can see, the results are better than when we run nodes in separate process groups. This is especially noticeable in the delay between the `FPS detector` and `FPS visualiser`. The main reason is that the nodes execute in a single container, which ensures a `shared address space` for them. This gives us a new option as well: using `intra-process communication` inside the container instead of `RMW`. This should reduce serialization overhad inside the container. 

[commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/507ba3c2e9206d06077c553bbfd6c5074e6f366a)

We should warm up the system and run benchmark tests with more promising parallelism combinations. Note that running Foxglove Bridge avoids communication overhead when there are active subscriptions on the topics.


| Execution Mode | Callback Threads | NCNN threads | FPS detector | FPS visualiser | Average CPU usage | CPU temp (start) | CPU temp (end) | Total PSS (start) | Total PSS (end) |
|---|---|---|---|---|---|---|---|---|---|
| **process** | 2 | 1 | 5.82 | 4.66 | 70.68 | 57.45 | 61.84 | 2727 | 2579 |
| **process** | 1 | 2 | 5.58 | 4.6 | 65.14 | 56.97 | 61.84 | 5273 | 2580 |
| **container no intra process communication** | 2 | 1 | 6.62 | 6.53 | 84.99 | 57.94 | 65.24 | 2469 | 2474 |
| **container no intra process communication** | 1 | 2 | 6.72 | 6.73 | 77.11 | 61.35 | 65.73 | 2463 | 2449 |
| **container intra process communication** | 2 | 1 | 6.87 | 6.76 | 83.45 | 59.89 | 64.27 | 2489 | 2496 |
| **container intra process communication** | 1 | 2 | 6.88 | 6.88 | 75.47 | 62.81 | 66.7 | 2473 | 2456 |
| **Intra + zero-copy and allocators optimization** | 2 | 1 | 7.16 | 7.1 | 83.45 | 59.4 | 67.19 | 3894 | 3888 |
| **Intra + zero-copy and allocators optimization** | 1 | 2 | 7.02 | 7.01 | 75.19 | 61.35 | 65.73 | 3871 | 3875 |

# Lifecycle Nodes

Until now, we have been loading and unloading components or starting and stopping processes. Both approaches introduce overhead associated with repeated resource allocation, initialization, and destruction.

In our current implementations, resource management is tightly coupled to the lifetime of node instances.

To address this limitation, we can use `Lifecycle Nodes` together with a `Lifecycle Manager`. This provides a standardized mechanism for controlling node states and managing their resources without destroying and recreating the nodes.

Expensive resources can remain initialized while a node is inactive, reducing the overhead associated with subsequent activation.

    +---------------------------------------+

    |             Unconfigured              |
    |           Model not loaded            |
    +---------------------------------------+
                |               ^
    configure   |               | cleanup
    on_configure()              | on_cleanup()
                v               |
    +---------------------------------------+

    |               Inactive                |
    |          Resources retained           |
    +---------------------------------------+
                |               ^
    activate    |               | deactivate
    on_activate()               | on_deactivate()
                v               |
    +---------------------------------------+

    |                Active                 |
    |           Inference running           |
    +---------------------------------------+
                        |
                        | shutdown
                        v
                [ Finalized ]



| Primary state | ID | Purpose |
| :--- | :---: | :--- |
| **Unconfigured** | 1 | Node exists, working resources are not initialized |
| **Inactive** | 2 | Resources are ready, data processing is paused |
| **Active** | 3 | Full operation |
| **Finalized** | 4 | Operation completed |

### explore lifecycle node
make `lifecycle object_detector node` - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/38a21cd17292e907a3e71e92fc39ad68d6c55ceb)

check lifecycle nodes:
```bash
ros2 lifecycle nodes
```
**Note** `camera_ros` is not a lifecycle node.

run container:
```bash
ros2 run rclcpp_components component_container \
    --executor-type multi-threaded \
    --ros-args \
    -r __node:=cv_container \
    -r __ns:=/test \
    -p thread_num:=4
```

load camera:
```bash
ros2 component load \
    /test/cv_container \
    camera_ros \
    camera::CameraNode \
    --node-name camera_01 \
    --node-namespace /test \
    -e use_intra_process_comms:=true
```
load object detector:
```bash
ros2 launch \
    object_detector \
    lifecycle_object_detector.launch.py \
    container_fqn:=/test/cv_container \
    namespace:=/test \
    image_topic:=/test/camera_01/image_raw
```

check components, you should see camera and object detector nodes:
```bash
ros2 component list
```

check object detector lifecycle node current state:
```bash
ros2 lifecycle get /test/object_detector
```
> unconfigured [1]
Take a look at the `RosGraph`: there are currently no topics or subscriptions related to the object detector. They are created in the `active` state.
check available transitions:
```bash
ros2 lifecycle list /test/object_detector
```
congigure the node:
```bash
ros2 lifecycle set /test/object_detector configure
```
the same terminal output
> Transitioning successful
container terminal output:
    [INFO] [1797598887.292234039] [test.object_detector]: LifecycleObjectDetector created<br>
    [INFO] [1797599551.108557994] [test.object_detector]: Loading NCNN model: /ros2-ws/assets/cv_models/yolo26n_ncnn_model/model.ncnn.param<br>
    [INFO] [1797599551.402561023] [test.object_detector]: ObjectDetector initialized: model loaded in 293.299309 ms, input=320x320, NCNN threads=2 inference_workers=1

NCNN model is loaded

check transition:
```bash
ros2 lifecycle get /test/object_detector 
```
> inactive [2]

check available transitions in this state:
```bash
ros2 lifecycle list /test/object_detector
```
<pre>
- cleanup [2]
	Start: inactive
	Goal: cleaningup
- activate [3]
	Start: inactive
	Goal: activating
- shutdown [6]
	Start: inactive
	Goal: shuttingdown
</pre>

start inference:
```bash
ros2 lifecycle set /test/object_detector activate
```
stop:
```bash
ros2 lifecycle set /test/object_detector deactivate
```
Now publiser, subscriber and timer are destroyed. If you still can see them in your Foxglove RosGraph - rerun the bridge.

you can play a little by toggling `activate` and `deactivate` commands =)

for realising NCNN model:
```bash
ros2 lifecycle set /test/object_detector deactivate
ros2 lifecycle set /test/object_detector cleanup
```
### explore lifecycle events

```bash
ros2 topic echo /test/object_detector/transition_event
```

```bash
ros2 interface show \
    lifecycle_msgs/msg/TransitionEvent
```

```bash
ros2 interface show \
    lifecycle_msgs/srv/ChangeState
```

```bash
ros2 interface show \
    lifecycle_msgs/srv/GetState
```

add lifecycle visualiser - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/109e8df5f79569100de55d3f16e08fe99e49a7c3)

for attaching the visualiser to the container:
```bash
ros2 launch visualiser \
    lifecycle_detection_visualiser.launch.py \
    container_fqn:=/test/cv_container \
    namespace:=/test \
    image_topic:=/test/camera_01/image_raw \
    detection_result_topic:=/test/object_detector/result
```

manage node's lifecycle and `RosGraph`.

## LifecycleManager
available standart services for for `lifecycle nodes` managment:

| Service | Interface |
| :--- | :--- |
| `~/get_state` | `lifecycle_msgs/srv/GetState` |
| `~/change_state` | `lifecycle_msgs/srv/ChangeState` |
| `~/get_available_states` | `lifecycle_msgs/srv/GetAvailableStates` |
| `~/get_available_transitions` | `lifecycle_msgs/srv/GetAvailableTransitions` |
| `~/get_transition_graph` | `lifecycle_msgs/srv/GetAvailableTransitions` |


| Property | Process | Container | Lifecycle |
| :--- | :--- | :--- | :--- |
| Separate manager process | Yes | Yes | Yes |
| Persistent component container | No | Yes | Yes |
| Components before ARM | Absent | Absent | Loaded |
| Camera before ARM | Stopped | Absent | Active |
| NCNN before ARM | Not loaded | Not loaded | Loaded |
| ARM | Start process | LoadNode | Activate |
| DISARM | Stop process | UnloadNode | Deactivate |
| IPC for CV pipeline | No | Yes | Yes |
| Trigger contract | Shared | Shared | Shared |

now we can startum the system by command:
```bash
ros2 launch robot_bringup robot.launch.py cv_manager_type:=lifecycle
```

## benchmark tests
```bash
sudo apt update

sudo apt install -y \
    python3-psutil \
    python3-yaml
```

```bash
chmod +x scripts/benchmark.py
```
check combinations count
```bash
python3 scripts/benchmark.py --dry-run
```

test config - [benchmark.yaml](../../ros2-ws/scripts/benchmark.yaml)

### Benchmark results and conclusions [bencmark_results.csv](../../ros2-ws/src/lessons/lesson_07/benchmark/bencmark_results.csv)
![fps_heatmaps](../attachments/images/lesson_07_benchmark_plots/01_fps_heatmaps.png)
![p50_heatmaps](../attachments/images/lesson_07_benchmark_plots/02_p50_heatmaps.png)
![p95_heatmaps](../attachments/images/lesson_07_benchmark_plots/03_p95_heatmaps.png)
![cpu_heatmaps](../attachments/images/lesson_07_benchmark_plots/04_cpu_heatmaps.png)


A total of 80 configurations were evaluated on `Raspberry Pi 4B`, covering three subsystem management strategies, different `NCNN` thread counts, inference worker counts, and `intra-process communication` settings. **The optimal configuration** across all five deployment variants was **2 NCNN threads and 1 inference** worker, providing both the **highest visualisation** throughput and the **lowest P95 end-to-end latency** within each variant. **The best overall result** was achieved with `ContainerManager` and `IPC enabled`, reaching **7.405 FPS** with a visualisation `P50 latency` of **226.7 ms** and `P95 latency` of **276.4 ms** at **71.5% CPU utilisation**. Increasing the number of inference workers beyond one generally increased CPU utilisation and end-to-end latency without providing a consistent throughput improvement. **IPC improved visualisation throughput and reduced `P95` latency in all 32 matched comparisons**. `LifecycleManager` with `IPC` enabled achieved **7.094 FPS** and a `P95` latency of **284.2 ms** using the optimal thread configuration. Under this configuration, `LifecycleManager` delivered the `first processed image` approximately **5.1 times faster** after the activation trigger than `ContainerManager`. `ProcessManager` exhibited lower visualisation throughput and significantly longer shutdown times. `LifecycleManager` with `IPC` enabled offers the **preferred balance** for frequently activated CV subsystems, while `ContainerManager` achieved the **highest steady-state performance** in this benchmark.
___

### impact of inference workers
![workers_scaling](../attachments/images/lesson_07_benchmark_plots/05_workers_scaling.png)
Medians for each worker count across all 80 experiments:

| Workers | Visualiser FPS | P95 latency, ms | CPU |
| :--- | :--- | :--- | :--- |
| 1 | 6.353 | 306.55 | 72.4% |
| 2 | 6.480 | 460.42 | 85.2% |
| 3 | 6.061 | 640.48 | 95.2% |
| 4 | 4.883 | 826.57 | 98.6% |

When scaling from one to four workers:
- Median P95 latency increased by approximately 2.7x.
- CPU usage rose by 26.2 percentage points.
- Median Visualiser FPS decreased by 23.1%.

This effect is particularly evident when fixed at two NCNN threads:

| NCNN threads | Workers | Visualiser FPS | P95, ms | CPU |
| :--- | :--- | :--- | :--- | :--- |
| 2 | 1 | 6.917 | 284.16 | 72.1% |
| 2 | 2 | 6.483 | 445.67 | 94.5% |
| 2 | 3 | 6.244 | 633.36 | 95.7% |
| 2 | 4 | 5.011 | 821.41 | 99.2% |

The results align with the hypothesis of thread oversubscription, CPU contention, and processor cache thrashing. Pinpointing the exact root causes would require additional profiling with `perf`.

Simply implementing concurrent inference does not guarantee a performance gain.
___
### impact of IPC
![ipc_impact](../attachments/images/lesson_07_benchmark_plots/06_ipc_impact.png)
We obtained 16 pairs for ContainerManager and 16 pairs for LifecycleManager.

| Metric | Container + IPC | Lifecycle + IPC |
| :--- | :--- | :--- |
| Median change in Detector FPS | +0.178 | +0.177 |
| Median change in Visualiser FPS | +0.223 | +0.189 |
| Median change in Visualiser P95 | −16.36 ms | −14.65 ms |
| Median change in CPU | −0.35 pp | −0.45 pp |
| Median change in Total PSS end | −19.62 MiB | −6.08 MiB |
| Cases of increased Visualiser FPS | 16/16 | 16/16 |
| Cases of decreased Visualiser P95 | 16/16 | 16/16 |

Across all 32 paired comparisons, IPC improved Visualiser FPS and P95 latency.
___
### Subsystem Management Speed Comparison
![activation](../attachments/images/lesson_07_benchmark_plots/08_activation.png)
Medians across 16 configurations for each deployment.

| Manager | Ready, s | Trigger → Detection, ms | Trigger → Image, ms | Shutdown, s |
| :--- | :--- | :--- | :--- | :--- |
| Process | 4.31 | 4922 | 5401 | 25.56 |
| Container | 4.84 | 1806 | 1840 | 7.24 |
| Container + IPC | 4.55 | 1892 | 1969 | 7.08 |
| Lifecycle | 8.56 | 537 | 587 | 8.25 |
| Lifecycle + IPC | 8.51 | 542 | 634 | 8.29 |

This clearly demonstrates the shift of computational overhead from the moment of activation to the pre-initialization phase.

`LifecycleManager` requires more time to reach initial system readiness, but delivers results significantly faster after a trigger.

For the optimal configuration of 2 NCNN threads × 1 worker:

| Manager | Trigger → Detection | Trigger → Image |
| :--- | :--- | :--- |
| Process | 5783 ms | 5828 ms |
| Container | 1700 ms | 1735 ms |
| Container + IPC | 1732 ms | 1774 ms |
| Lifecycle | 404 ms | 444 ms |
| Lifecycle + IPC | 323 ms | 349 ms |

Lifecycle + IPC delivered the first processed image:
- 16.7x faster than ProcessManager.
- 5.1x faster than ContainerManager + IPC.

This comparison covers the entire implemented subsystem preparation architecture, including the continuously active camera in the lifecycle deployment.
___
### Best configurations
![deployment](../attachments/images/lesson_07_benchmark_plots/07_deployment.png)
![resources](../attachments/images/lesson_07_benchmark_plots/09_resources.png)
![fps_latency](../attachments/images/lesson_07_benchmark_plots/11_fps_latency.png)
![cpu_latency](../attachments/images/lesson_07_benchmark_plots/12_cpu_latency.png)

| test_id | mode | ncnn_threads | inference_workers | visualiser_fps | visualiser_p95_ms | cpu_avg_pct |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| 21 | Container | 2 | 1 | 6.878 | 294.743 | 73.1 |
| 37 | Container + IPC | 2 | 1 | 7.405 | 276.436 | 71.5 |
| 53 | Lifecycle | 2 | 1 | 6.917 | 292.736 | 72.9 |
| 69 | Lifecycle + IPC | 2 | 1 | 7.094 | 284.163 | 72.1 |
| 5 | Process | 2 | 1 | 4.883 | 279.429 | 61.0 |
___
### Which Configuration Should We Choose for the Robot?

```yaml
/**/object_detector:
  ros__parameters:
    num_threads: 2
    inference_workers: 1
```

```bash
ros2 launch robot_bringup robot.launch.py \
    cv_manager_type:=lifecycle \
    cv_intra_process_comms:=true
```

#### Comparison of the Two Finalists

| Metric | Container + IPC | Lifecycle + IPC |
| :--- | :--- | :--- |
| Test ID | 37 | 69 |
| Detector FPS | 7.405 | 7.094 |
| Visualiser FPS | 7.405 | 7.094 |
| Detector P50 | 214.15 ms | 218.39 ms |
| Detector P95 | 263.61 ms | 272.10 ms |
| Visualiser P50 | 226.73 ms | 231.47 ms |
| Visualiser P95 | 284.16 ms | 284.16 ms |
| CPU | 71.5% | 72.1% |
| Trigger → Image | 1773.58 ms | 348.75 ms |
| Shutdown | 6.77 s | 8.07 s |

By choosing `LifecycleManager`, we trade approximately 4.2% of peak throughput for an roughly fivefold speedup in readiness after a trigger.

