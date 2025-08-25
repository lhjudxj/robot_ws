语音导览机器人说明

硬件配置：思岚s2激光雷达+松灵ranger miniV2底盘

方案：gmapping+amcl+move_base

更新：解决了语音不同步问题

语音：https://bingda.yuque.com/staff-hckvzc/ai5gkn/zqx93aiswum09skp
环境安装和准备
安装依赖库

pip install sherpa_onnx==1.10.35 -i https://mirrors.cloud.tencent.com/pypi/simple 
pip install soundfile -i https://mirrors.cloud.tencent.com/pypi/simple 
pip install sounddevice -i https://mirrors.cloud.tencent.com/pypi/simple 

sudo apt install libportaudio2

获取ROS功能包
cd ~/catkin_ws/src
git clone https://gitee.com/bingda-robot/sherpa_onnx_ros.git

部署方法：
1.在~/.bashrc中修改全局路径
2.设置robot_voice系统搜索动态链接库的路径，路径在install/share/robot_voice/lib
3.修改robot.sh中部分文件的路径，在robot_navigation.launch中修改yalm文件的路径
4.创建地图，在robot_navigation.launch中修改地图路径
5.在robot.sh中设置初始点位置，在exploring_slam.py文件中设置目标点



### 各个包的介绍：

    gazebo_car-master:是一个小车的gazebo仿真，提供navigation所有通信接口
    
    my_robot_name_2dnav:导览机器人导航包的配置文件和启动文件。
    
    navigation：导航包
    参考链接：http://wiki.ros.org/navigation/Tutorials/RobotSetup
    
    ranger_ros-main:机器人底盘的ros包
    启动命令：
    sudo modprobe gs_usb
    sudo ip link set can0 up type can bitrate 500000
    roslaunch ranger_base ranger_mini_v2.launch
    
    查看原始通信数据：
    sudo modprobe gs_usb
    sudo ip link set can0 up type can bitrate 500000
    candump can0
    
    robot_voice:能将字符串消息转语音文件并播放
    
    在配置install时要设置系统搜索动态链接库的路径，路径在install/share/robot_voice/lib
    启动命令：
    rosrun robot_voice robot_voice_node
    订阅的消息话题:/robot/voice
    
    rplidar_ros:雷达驱动包
    启动命令：
    roslaunch rplidar_ros rplidar_s2.launch
    若提示USB权限不够：
    sudo chmod 666 /dev/ttyUSB0
    
    simulation_gazebo:仿真小车配套的navigation的配置文件和启动文件
    
    slam_gmapping:2D激光建图包
    

### 建图操作：

````
```
需要先启动2D激光雷达：
roslaunch rplidar_ros rplidar_s2.launch
启动激光雷达滤波，降低采样率和滤波：
rosrun rplidar_ros scan_low_gmapping.py

启动/tf树
rosrun robot_setup_tf_tutorial tf_broadcaster	

启动小车，读取里程计信息：
sudo modprobe gs_usb
sudo ip link set can0 up type can bitrate 500000
roslaunch ranger_base ranger_mini_v2.launch

启动建图节点：
rosrun gmapping slam_gmapping scan:=scan_low
可选选项：scan:=you_scan_name _odom_frame:=you_odom_name

保存地图：
rosrun map_server map_saver -f <map_name>

```
````



### 真实机器人启动流程:

底盘的can通信启动（如果设置了can通信的自启动则不需要）：

```
sudo modprobe gs_usb
sudo ip link set can0 up type can bitrate 500000
```

### 运行导航脚本   

/home/hnu/hnu/robot/gz_robot/robot.sh
 最后将遥控器打到指令控制模式才可以运动

