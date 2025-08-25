#include "ros/ros.h"
#include "nav_msgs/Odometry.h"
#include "nav_msgs/Path.h"
#include "geometry_msgs/PoseStamped.h"
#include "geometry_msgs/Pose.h"

class Odom2Path
{
public:
    Odom2Path(){
        
        // 初始化最后一个位姿为原点
        last_pose.position.x = 0.0;
        last_pose.position.y = 0.0;
        last_pose.position.z = 0.0;
        last_pose.orientation.x = 0.0;
        last_pose.orientation.y = 0.0;
        last_pose.orientation.z = 0.0;
        last_pose.orientation.w = 1.0;
        // 将原点添加进路径
        appendLastPose();

        // 创建订阅方，订阅里程计消息
        odom_sub = nh.subscribe("/odom", 10, &Odom2Path::Odom_Cb, this);

        // 创建发布方，发布轨迹信息
        path_pub = nh.advertise<nav_msgs::Path>("/path", 10);
    }
private:
    //初始化节点句柄
    ros::NodeHandle nh;
    ros::Subscriber odom_sub;
    ros::Publisher path_pub;
    std::vector<geometry_msgs::PoseStamped> poses;// 用于保存路径中的途经点的集合
    geometry_msgs::Pose last_pose;

    void Odom_Cb(const nav_msgs::Odometry::ConstPtr& odom)
    {
        // 获取当前位姿信息
        geometry_msgs::Pose current_pose = odom->pose.pose;

        // 计算与上一位姿之间的直线距离
        double distance = getDistance(current_pose);

        // 如果符合条件(直线距离大于40cm)，就组织新的轨迹信息
        if (distance >= 0.4)
        {
            last_pose = current_pose;
            appendLastPose(); //将当前途径点加入集合
        }

        // 周期性发布轨迹信息,无论是否添加新的途径点数据
        publishPath();
    }

    // 将点添加进数组
    void appendLastPose()
    {
        geometry_msgs::PoseStamped ps;
        ps.header.stamp = ros::Time::now();
        ps.header.frame_id = "odom";
        ps.pose = last_pose;

        // 追加进集合
        poses.push_back(ps);
    }

    // 发布数据
    void publishPath()
    {   
        // 组织Path数据
        nav_msgs::Path path_msg;
        path_msg.header.stamp = ros::Time::now();
        path_msg.header.frame_id = "odom";
        path_msg.poses = poses;
        // 发布
        path_pub.publish(path_msg);
    }

    // 计算当前位姿与集合最后一个途径点的直线距离
    double getDistance(const geometry_msgs::Pose& current_pose)
    {
        double dx = current_pose.position.x - last_pose.position.x;
        double dy = current_pose.position.y - last_pose.position.y;

        return sqrt(pow(dx,2) + pow(dy, 2));
    }


};

int main(int argc, char * argv[])
{
    ros::init(argc,argv,"odom2path");

    Odom2Path odom2path;
    ros::spin();
    return 0;

}
