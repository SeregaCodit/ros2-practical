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


So let's use `Reetrant` - commit