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
| Версія camera_ros | 0.7.0 |
| ROS encoding | bgr8 |
| libcamera pixel format | RGB888 |
| imgsz | 640x480 |
| FPS | 10 |
| Bandwidth, MB/s | 9.3 |
| CPU usage, % | 13.9 |
| RSS, MiB | 138656 |
| threads | 26 |
| Publisher QoS | `RELIABLE`<br>`KEEP_LAST (1)`<br>`VOLATILE`|


