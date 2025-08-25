#!/usr/bin/env python3
# -*- coding: utf-8 -*-
 
import rospy  
import actionlib  
from actionlib_msgs.msg import *  
from geometry_msgs.msg import Pose, PoseWithCovarianceStamped, Point, Quaternion, Twist  
from move_base_msgs.msg import MoveBaseAction, MoveBaseGoal  
from random import sample  
from math import pow, sqrt  
from std_msgs.msg import String
import time

# 新增导入
from nav_msgs.msg import Odometry
from tf.transformations import euler_from_quaternion
import math
import csv,os
# 全局变量用于存储位姿数据
pose_x = pose_y = 0
amcl_quat_z = amcl_quat_w = amcl_yaw_deg = 0
odom_x = odom_y = 0
odom_quat_z = odom_quat_w = odom_yaw_deg = 0

class NavTest():  
    def __init__(self):  
        rospy.init_node('mul_nav', anonymous=True)  
        rospy.on_shutdown(self.shutdown)  

        # 在每个目标位置暂停的时间 (单位：s)
        self.rest_time = rospy.get_param("~rest_time", 2)  

        # 是否仿真？  
        self.fake_test = rospy.get_param("~fake_test", False);  

        # 到达目标的状态  
        goal_states = ['PENDING', 'ACTIVE', 'PREEMPTED',   
                       'SUCCEEDED', 'ABORTED', 'REJECTED',  
                       'PREEMPTING', 'RECALLING', 'RECALLED',  
                       'LOST']  
        # 订阅 /amcl_pose 以获取机器人实时位置（用于计算路径距离、写入文件等）
        self.feedback_sub = rospy.Subscriber("/amcl_pose", PoseWithCovarianceStamped, self.amcl_pose_cb, queue_size=1)
        
        # 新增：订阅 /odom 话题
        rospy.Subscriber("/odom", Odometry, self.odom_pose_cb, queue_size=1)

        # 发布语音内容到 /robot/voice。
        self.broadcast_pub=rospy.Publisher("/robot/voice",String,queue_size=10)

        # 使用字典 locations 定义 3 个目标导航点。
        locations = dict()  



        # locations['1'] = Pose(Point(2.957, 1.030, 0.000), Quaternion(0.000, 0.000, 0.0000, 1.0000))
        # locations['2'] = Pose(Point(3.074, 4.728, 0.000),  Quaternion(0.000, 0.000, 0.0000, 1.0000))  
        # locations['3'] = Pose(Point(0.6094, 5.067, 0.000), Quaternion(0.000, 0.000, 0.7071, 0.7071))  
        # locations['4'] = Pose(Point(-2.561, 5.067, 0.000), Quaternion(0.000, 0.000, 0.7071, 0.7071))
        # locations['5'] = Pose(Point(-0.0058, -0.0826, 0.000), Quaternion(0.000, 0.000, 0.0000, 1.0000))
        locations['1'] = Pose(Point(2.0, 0.0, 0.000), Quaternion(0.000, 0.000, 0.0000, 1.0000))
        locations['2'] = Pose(Point(2.0, 2.0, 0.000),  Quaternion(0.000, 0.000, 0.0000, 1.0000))  
        locations['3'] = Pose(Point(0.0, 2.0, 0.000), Quaternion(0.000, 0.000, 0.0000, 1.0000))  
        locations['4'] = Pose(Point(0.0, 0.0, 0.000), Quaternion(0.000, 0.000, 0.0000, 1.0000))

        
        
        broadcast_content = dict()
        init_broad = dict()

        # 停留时间，用于播报语音
        broadcast_time = dict()  

        broadcast_time['1'] = 1
        broadcast_time['2'] = 1
        broadcast_time['3'] = 1
        broadcast_time['4'] = 1
        
        # 控制机器人底盘（cmd_vel）。
        # 使用 actionlib 客户端连接 move_base。

        # 发布控制机器人的消息  
        self.cmd_vel_pub = rospy.Publisher('cmd_vel', Twist, queue_size=5)  

        # 订阅move_base服务器的消息  
        self.move_base = actionlib.SimpleActionClient("move_base", MoveBaseAction)  

        rospy.loginfo("Waiting for move_base action server...")  

        # 60s等待时间限制  
        self.move_base.wait_for_server(rospy.Duration(60))  
        rospy.loginfo("Connected to move base server")  
  
        # 保存机器人的在rviz中的初始位置  
        initial_pose = PoseWithCovarianceStamped()  

        # 保存成功率、运行时间、和距离的变量  
        n_locations = len(locations)  
        n_goals = 0  
        n_successes = 0  
        i = 0  
        distance_traveled = 0  
        start_time = rospy.Time.now()  
        running_time = 0  
        location = ""  
        last_location = "" 


        # 确保有初始位置  
        while initial_pose.header.stamp == "":  
            rospy.sleep(2)  

        rospy.loginfo("Starting navigation test")  
        sequence = list(locations)
        # 开始主循环，随机导航  
        while not rospy.is_shutdown():  
            # 如果已经走完了所有点，再重新开始排序  
            if i == n_locations:  
                i = 0  
                # 如果最后一个点和第一个点相同，则跳过  
                if sequence[0] == last_location:  
                    i = 1  

            # 在当前的排序中获取下一个目标点  
            location = sequence[i]  

            # 跟踪行驶距离  
            # 使用更新的初始位置  
            if initial_pose.header.stamp == "":  
                distance = sqrt(pow(locations[location].position.x -   
                                    locations[last_location].position.x, 2) +  
                                pow(locations[location].position.y -   
                                    locations[last_location].position.y, 2))  
            else:  
                rospy.loginfo("Updating current pose.")  
                distance = sqrt(pow(locations[location].position.x -   
                                    initial_pose.pose.pose.position.x, 2) +  
                                pow(locations[location].position.y -   
                                    initial_pose.pose.pose.position.y, 2))  
                initial_pose.header.stamp = ""  

            # 存储上一次的位置，计算距离  
            last_location = location  

            # 计数器加1  
            i += 1  
            n_goals += 1  

            # 设定下一个目标点  
            self.goal = MoveBaseGoal()  
            self.goal.target_pose.pose = locations[location]  
            self.goal.target_pose.header.frame_id = 'map'  
            self.goal.target_pose.header.stamp = rospy.Time.now()  

            # 让用户知道下一个位置  
            rospy.loginfo("Going to: " + str(location))  

            # 向下一个位置进发  
            self.move_base.send_goal(self.goal)  

            # 五分钟时间限制  
            finished_within_time = self.move_base.wait_for_result(rospy.Duration(300))   

            # 查看是否成功到达  
            if not finished_within_time:  
                self.move_base.cancel_goal()  
                rospy.loginfo("Timed out achieving goal")  
            else:  
                state = self.move_base.get_state()  
                if state == GoalStatus.SUCCEEDED:  
                    rospy.loginfo("Goal succeeded!")  
                    n_successes += 1  
                    distance_traveled += distance  
                    rospy.loginfo("State:" + str(state))

                    with open("/home/hnu/robot_ws/src/path_rviz/path_data/amcl.txt", "a") as file:
                        # 格式: x y quat_z quat_w yaw_deg
                        file.write(f"x:{pose_x}   y:{pose_y}   z:{amcl_quat_z}   w:{amcl_quat_w}   {amcl_yaw_deg}度\n")
                    # 新增：保存odom位姿到另一个文件
                    with open("/home/hnu/robot_ws/src/path_rviz/path_data/odom.txt", "a") as odom_file:
                        odom_file.write(f"x:{odom_x} y:{odom_y} z:{odom_quat_z} w:{odom_quat_w} {odom_yaw_deg}度\n")


                    # 保存AMCL位姿到CSV文件（自动添加表头）
                    amcl_csv_path = "/home/hnu/robot_ws/src/path_rviz/path_data/amcl.csv"
                    # 检查文件是否存在，若不存在则写入表头
                    if not os.path.exists(amcl_csv_path) or os.stat(amcl_csv_path).st_size == 0:
                        with open(amcl_csv_path, "w", newline='') as amcl_file:
                            writer = csv.writer(amcl_file)
                            writer.writerow(["x", "y"])  # 写入表头
                    # 追加数据
                    with open(amcl_csv_path, "a", newline='') as amcl_file:
                        writer = csv.writer(amcl_file)
                        writer.writerow([pose_x, pose_y])

                    # 保存odom位姿到CSV文件（自动添加表头）
                    odom_csv_path = "/home/hnu/robot_ws/src/path_rviz/path_data/odom.csv"
                    # 检查文件是否存在，若不存在则写入表头
                    if not os.path.exists(odom_csv_path) or os.stat(odom_csv_path).st_size == 0:
                        with open(odom_csv_path, "w", newline='') as odom_file:
                            writer = csv.writer(odom_file)
                            writer.writerow(["x", "y"])  # 写入表头
                    # 追加数据
                    with open(odom_csv_path, "a", newline='') as odom_file:
                        writer = csv.writer(odom_file)
                        writer.writerow([odom_x, odom_y])

                    #播报文字
                    #self.broadcast_pub.publish(broadcast_content[location])
                    # print(self.move_base.action_client.ActionFeedback)
                    time.sleep(broadcast_time[location])
                    
                else:  
                  rospy.loginfo("Goal failed with error code: " + str(goal_states[state]))  

            # 运行所用时间  
            running_time = rospy.Time.now() - start_time  
            running_time = running_time.secs / 60.0  

            # 输出本次导航的所有信息  
            rospy.loginfo("Success so far: " + str(n_successes) + "/" +   
                          str(n_goals) + " = " +   
                          str(100 * n_successes/n_goals) + "%")  

            rospy.loginfo("Running time: " + str(trunc(running_time, 1)) +   
                          " min Distance: " + str(trunc(distance_traveled, 1)) + " m")  

            rospy.sleep(self.rest_time)  

    # 新增：odom位姿回调函数
    def odom_pose_cb(self, msg):
        global odom_x, odom_y, odom_quat_z, odom_quat_w, odom_yaw_deg
        
        # 获取位置
        odom_x = round(msg.pose.pose.position.x, 3)
        odom_y = round(msg.pose.pose.position.y, 3)
        
        # 获取四元数
        odom_quat_z = round(msg.pose.pose.orientation.z, 3)
        odom_quat_w = round(msg.pose.pose.orientation.w, 3)
        
        # 计算偏航角
        quaternion = (
            msg.pose.pose.orientation.x,
            msg.pose.pose.orientation.y,
            msg.pose.pose.orientation.z,
            msg.pose.pose.orientation.w
        )
        _, _, yaw_rad = euler_from_quaternion(quaternion)
        odom_yaw_deg = round(math.degrees(yaw_rad), 3)


    # 修改：将AMCL回调改为类方法
    def amcl_pose_cb(self, pose):
        global pose_x, pose_y, amcl_quat_z, amcl_quat_w, amcl_yaw_deg
        
        # 获取位置
        pose_x = round(pose.pose.pose.position.x, 3)
        pose_y = round(pose.pose.pose.position.y, 3)
        
        # 获取四元数
        amcl_quat_z = round(pose.pose.pose.orientation.z, 3)
        amcl_quat_w = round(pose.pose.pose.orientation.w, 3)
        
        # 计算偏航角
        quaternion = (
            pose.pose.pose.orientation.x,
            pose.pose.pose.orientation.y,
            pose.pose.pose.orientation.z,
            pose.pose.pose.orientation.w
        )
        _, _, yaw_rad = euler_from_quaternion(quaternion)
        amcl_yaw_deg = round(math.degrees(yaw_rad), 3)

    def update_initial_pose(self, initial_pose):  
        self.initial_pose = initial_pose  

    def shutdown(self):  
        rospy.loginfo("Stopping the robot...")  
        self.move_base.cancel_goal()  
        rospy.sleep(2)  
        self.cmd_vel_pub.publish(Twist())  
        rospy.sleep(1)  


# 保留小数位函数 用于保留 f 的 n 位小数。
def trunc(f, n):  
    slen = len('%.*f' % (n, f))  

    return float(str(f)[:slen])  

if __name__ == '__main__':  
    try:  
        NavTest()  
        rospy.spin()  

    except rospy.ROSInterruptException:  
        rospy.loginfo("Exploring SLAM finished.")
