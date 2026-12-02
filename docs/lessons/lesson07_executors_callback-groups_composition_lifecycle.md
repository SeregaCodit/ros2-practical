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


add model to assets folder and add 'vision_msgs' to the `Dockerfile` - [commit](https://github.com/SeregaCodit/ros2-practical/pull/11/changes/8c978f448c4dd446440ad7a8029e0983a05bdbf7)