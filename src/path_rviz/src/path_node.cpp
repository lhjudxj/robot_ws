#include <ros/ros.h>
#include <nav_msgs/Path.h>
#include <nav_msgs/Odometry.h>
#include <geometry_msgs/PoseStamped.h>
#include <geometry_msgs/PoseWithCovarianceStamped.h>
#include <fstream> // 添加文件流支持
#include <signal.h> // 添加信号处理支持
#include <ros/package.h>

class PathRecorder {
public:
    PathRecorder() : nh_("~") {
        // 初始化发布器
        odom_path_pub_ = nh_.advertise<nav_msgs::Path>("/odom_path", 10);
        amcl_path_pub_ = nh_.advertise<nav_msgs::Path>("/amcl_path", 10);
        
        // 订阅数据源
        odom_sub_ = nh_.subscribe("/odom", 10, &PathRecorder::odomCallback, this);
        amcl_sub_ = nh_.subscribe("/amcl_pose", 10, &PathRecorder::amclCallback, this);
        
        // 获取输出文件路径参数（带默认值）
        std::string default_path = "/home/hnu/robot_ws";
        nh_.param("output_path", output_path_, default_path);
        
        // 确保目录存在
        EnsureDirectoryExists(output_path_);
        
        // 创建CSV文件并写入表头
        InitCSVFiles();
    }

    ~PathRecorder() {
        // 节点关闭时保存数据
        SaveData();
    }

    void odomCallback(const nav_msgs::Odometry::ConstPtr& msg) {
        // 提取位姿并添加到路径
        geometry_msgs::PoseStamped pose;
        pose.header = msg->header;
        pose.pose = msg->pose.pose;

        // 添加到路径
        odom_path_.poses.push_back(pose);
        odom_path_.header.stamp = ros::Time::now();
        odom_path_.header.frame_id = "map";

        // 发布更新后的路径
        odom_path_pub_.publish(odom_path_);
        
        // 保存到CSV文件（实时保存选项）
        SavePoseToCSV(odom_csv_file_, pose, "odom");
    }

    void amclCallback(const geometry_msgs::PoseWithCovarianceStamped::ConstPtr& msg) {
        geometry_msgs::PoseStamped pose;
        pose.header = msg->header;
        pose.pose = msg->pose.pose;
        
        amcl_path_.poses.push_back(pose);
        amcl_path_.header.stamp = ros::Time::now();
        amcl_path_.header.frame_id = "map";
                
        amcl_path_pub_.publish(amcl_path_);
        
        // 保存到CSV文件
        SavePoseToCSV(amcl_csv_file_, pose, "amcl");
    }

private:
    ros::NodeHandle nh_;
    ros::Publisher odom_path_pub_, amcl_path_pub_;
    ros::Subscriber odom_sub_, amcl_sub_;
    nav_msgs::Path odom_path_, amcl_path_;
    std::string output_path_;
    std::ofstream odom_csv_file_, amcl_csv_file_;

    // 确保目录存在
    void EnsureDirectoryExists(const std::string& path) {
        std::string cmd = "mkdir -p " + path;
        if (system(cmd.c_str())) {
            ROS_WARN("Failed to create directory: %s", path.c_str());
        }
    }
    
    // 初始化CSV文件
    void InitCSVFiles() {
        std::string odom_file = output_path_ + "/odom_path.csv";
        std::string amcl_file = output_path_ + "/amcl_path.csv";
        
        odom_csv_file_.open(odom_file.c_str());
        amcl_csv_file_.open(amcl_file.c_str());
        
        if (odom_csv_file_.is_open()) {
            odom_csv_file_ << "timestamp,source,x,y,z,qx,qy,qz,qw\n";
            ROS_INFO("Odom path will be saved to: %s", odom_file.c_str());
        }
        
        if (amcl_csv_file_.is_open()) {
            amcl_csv_file_ << "timestamp,source,x,y,z,qx,qy,qz,qw\n";
            ROS_INFO("AMCL path will be saved to: %s", amcl_file.c_str());
        }
    }
    
    // 保存位姿到CSV
    void SavePoseToCSV(std::ofstream& file, const geometry_msgs::PoseStamped& pose, const std::string& source) {
        if (file.is_open()) {
            file << std::fixed << std::setprecision(6)
                 << pose.header.stamp.toSec() << ","
                 << source << ","
                 << pose.pose.position.x << ","
                 << pose.pose.position.y << ","
                 << pose.pose.position.z << ","
                 << pose.pose.orientation.x << ","
                 << pose.pose.orientation.y << ","
                 << pose.pose.orientation.z << ","
                 << pose.pose.orientation.w << "\n";
        }
    }
    
    // 节点关闭时保存所有数据
    void SaveData() {
        if (odom_csv_file_.is_open()) odom_csv_file_.close();
        if (amcl_csv_file_.is_open()) amcl_csv_file_.close();
        ROS_INFO("All path data saved to %s", output_path_.c_str());
    }
};

// 信号处理函数
void sigintHandler(int sig) {
    ros::shutdown();
}

int main(int argc, char** argv) {
    ros::init(argc, argv, "path_node", ros::init_options::NoSigintHandler);
    signal(SIGINT, sigintHandler); // 注册自定义信号处理器
    
    PathRecorder recorder;
    ros::spin();
    
    return 0;
}