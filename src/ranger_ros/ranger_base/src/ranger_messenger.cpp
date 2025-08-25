/**
* @file ranger_messenger.cpp
* @date 2021-04-20
* @brief
*
# @copyright Copyright (c) 2021 AgileX Robotics
* @copyright Copyright (c) 2023 Weston Robot Pte. Ltd.
*/

#include "ranger_base/ranger_messenger.hpp"

#include <cmath>

#include <ros/ros.h>

#include <nav_msgs/Odometry.h>
#include <tf/transform_broadcaster.h>

#include "ranger_msgs/ActuatorState.h"
#include "ranger_msgs/DriverState.h"
#include "ranger_msgs/MotorState.h"
#include "ranger_msgs/MotionState.h"
#include "ranger_msgs/SystemState.h"
#include "ranger_msgs/TriggerParkMode.h"
#include "ranger_msgs/RsStatus.h"

#include "ranger_base/ranger_params.hpp"
#include "ranger_base/kinematics_model.hpp"

using namespace ros;
using namespace ranger_msgs;

namespace westonrobot {
namespace {
double DegreeToRadian(double x) { return x * M_PI / 180.0; }
}  // namespace

// 添加以下成员变量 用于计算协方差
boost::array<double, 36> pose_covariance_;
boost::array<double, 36> twist_covariance_;
double position_variance_;
double orientation_variance_;
double linear_velocity_variance_;
double angular_velocity_variance_;
///////////////////////////////////////////////////////////////////////////////////

RangerROSMessenger::RangerROSMessenger(ros::NodeHandle* nh) : nh_(nh) {
  //加载参数
  LoadParameters();

  // 根据型号创建机器人实例
  // connect to robot and setup ROS subscription
  if (robot_type_ == RangerSubType::kRangerMiniV1) {
    robot_ = std::make_shared<RangerRobot>(RangerRobot::Variant::kRangerMiniV1);
  } else if (robot_type_ == RangerSubType::kRangerMiniV2) {
    robot_ = std::make_shared<RangerRobot>(RangerRobot::Variant::kRangerMiniV2);
  } else if (robot_type_ == RangerSubType::kRangerMiniV3) {
    robot_ = std::make_shared<RangerRobot>(RangerRobot::Variant::kRangerMiniV3);
  } else {
    robot_ = std::make_shared<RangerRobot>(RangerRobot::Variant::kRanger);
  }

  // 连接CAN总线并启用控制模式
  if (port_name_.find("can") != std::string::npos) {
    if (!robot_->Connect(port_name_)) {
      ROS_ERROR("Failed to connect to the CAN port");
      ros::shutdown();
    }
    robot_->EnableCommandedMode();
  } else {
    ROS_ERROR("Invalid port name: %s", port_name_.c_str());
    ros::shutdown();
  }

  SetupSubscription();// 设置ROS订阅/发布
}

// 主循环（Run）与状态发布​
void RangerROSMessenger::Run() {
  ros::Rate rate(update_rate_); // 默认50Hz
  while (ros::ok()) {
    PublishStateToROS();        // 发布所有状态
    ros::spinOnce();
    rate.sleep();
  }
}

//加载参数
void RangerROSMessenger::LoadParameters() {
  // load parameter from launch files
  nh_->param<std::string>("port_name", port_name_, std::string("can0"));
  nh_->param<std::string>("robot_model", robot_model_, std::string("ranger"));
  nh_->param<std::string>("odom_frame", odom_frame_, std::string("odom"));
  nh_->param<std::string>("base_frame", base_frame_, std::string("base_link"));
  nh_->param<int>("update_rate", update_rate_, 50);
  nh_->param<std::string>("odom_topic_name", odom_topic_name_,std::string("odom"));
  nh_->param<bool>("publish_odom_tf", publish_odom_tf_, false);

  // 添加协方差参数加载
  nh_->param<double>("position_variance", position_variance_, 0.001);
  nh_->param<double>("orientation_variance", orientation_variance_, 0.1);
  nh_->param<double>("linear_velocity_variance", linear_velocity_variance_, 0.02);
  nh_->param<double>("angular_velocity_variance", angular_velocity_variance_, 1e3);  

  // 初始化协方差矩阵（6x6矩阵展平为36元素数组）
  pose_covariance_ = {{
    position_variance_, 0, 0, 0, 0, 0,
    0, position_variance_, 0, 0, 0, 0,
    0, 0, 1e6, 0, 0, 0,       // Z轴方差极大（忽略）
    0, 0, 0, 1e6, 0, 0,       // Roll方差极大
    0, 0, 0, 0, 1e6, 0,       // Pitch方差极大
    0, 0, 0, 0, 0, orientation_variance_
  }};

  twist_covariance_ = {{
      linear_velocity_variance_, 0, 0, 0, 0, 0,
      0, 1e6, 0, 0, 0, 0,       // Y方向速度方差极大
      0, 0, 1e6, 0, 0, 0,       // Z方向速度方差极大
      0, 0, 0, 1e6, 0, 0,       // 角速度X方差极大
      0, 0, 0, 0, 1e6, 0,       // 角速度Y方差极大
      0, 0, 0, 0, 0, angular_velocity_variance_
  }};

  ROS_INFO(
      "Successfully loaded the following parameters: \n port_name: %s\n "
      "robot_model: %s\n odom_frame: %s\n base_frame: %s\n "
      "update_rate: %d\n odom_topic_name: %s\n "
      "publish_odom_tf: %d\n",
      port_name_.c_str(), robot_model_.c_str(), odom_frame_.c_str(),
      base_frame_.c_str(), update_rate_, odom_topic_name_.c_str(),
      publish_odom_tf_);

  // load robot parameters加载机器人模型参数和型号
  if (robot_model_ == "ranger_mini_v1") {
    robot_type_ = RangerSubType::kRangerMiniV1;

    robot_params_.track = RangerMiniV1Params::track;
    robot_params_.wheelbase = RangerMiniV1Params::wheelbase;
    robot_params_.max_linear_speed = RangerMiniV1Params::max_linear_speed;
    robot_params_.max_angular_speed = RangerMiniV1Params::max_angular_speed;
    robot_params_.max_speed_cmd = RangerMiniV1Params::max_speed_cmd;
    robot_params_.max_steer_angle_ackermann =
        RangerMiniV1Params::max_steer_angle_ackermann;
    robot_params_.max_steer_angle_parallel =
        RangerMiniV1Params::max_steer_angle_parallel;
    robot_params_.max_round_angle = RangerMiniV1Params::max_round_angle;
    robot_params_.min_turn_radius = RangerMiniV1Params::min_turn_radius;
  } else {
    if (robot_model_ == "ranger_mini_v2") {
      robot_type_ = RangerSubType::kRangerMiniV2;

      robot_params_.track = RangerMiniV2Params::track;
      robot_params_.wheelbase = RangerMiniV2Params::wheelbase;
      robot_params_.max_linear_speed = RangerMiniV2Params::max_linear_speed;
      robot_params_.max_angular_speed = RangerMiniV2Params::max_angular_speed;
      robot_params_.max_speed_cmd = RangerMiniV2Params::max_speed_cmd;
      robot_params_.max_steer_angle_ackermann =
          RangerMiniV2Params::max_steer_angle_ackermann;
      robot_params_.max_steer_angle_parallel =
          RangerMiniV2Params::max_steer_angle_parallel;
      robot_params_.max_round_angle = RangerMiniV2Params::max_round_angle;
      robot_params_.min_turn_radius = RangerMiniV2Params::min_turn_radius;
    } else {
      robot_type_ = RangerSubType::kRanger;

      robot_params_.track = RangerParams::track;
      robot_params_.wheelbase = RangerParams::wheelbase;
      robot_params_.max_linear_speed = RangerParams::max_linear_speed;
      robot_params_.max_angular_speed = RangerParams::max_angular_speed;
      robot_params_.max_speed_cmd = RangerParams::max_speed_cmd;
      robot_params_.max_steer_angle_ackermann =
          RangerParams::max_steer_angle_ackermann;
      robot_params_.max_steer_angle_parallel =
          RangerParams::max_steer_angle_parallel;
      robot_params_.max_round_angle = RangerParams::max_round_angle;
      robot_params_.min_turn_radius = RangerParams::min_turn_radius;
    }
  }
  parking_mode_ = false;
}

// 发布者​​：系统状态（/system_state）、里程计（/odom）、电池状态等。
// ​​订阅者​​：运动指令（/cmd_vel）通过回调函数 TwistCmdCallback处理。
// ​​服务​​：parking_service触发停车模式，实现请求-响应模型

//ROS接口设置
void RangerROSMessenger::SetupSubscription() {
  // publisher
  system_state_pub_ =  nh_->advertise<ranger_msgs::SystemState>("/system_state", 10);
  motion_state_pub_ =  nh_->advertise<ranger_msgs::MotionState>("/motion_state", 10);
  actuator_state_pub_ = nh_->advertise<ranger_msgs::ActuatorStateArray>("/actuator_state", 10);//执行器？
  odom_pub_ = nh_->advertise<nav_msgs::Odometry>(odom_topic_name_, 10);
  battery_state_pub_ = nh_->advertise<ranger_msgs::BatteryState>("/battery_state", 10);
  rs_state_pub_ =  nh_->advertise<ranger_msgs::RsStatus>("rs_state",10);

  // subscriber
  motion_cmd_sub_ = nh_->subscribe<geometry_msgs::Twist>(
      "/cmd_vel", 5, &RangerROSMessenger::TwistCmdCallback, this);

  light_cmd_subscriber_ = nh_->subscribe<ranger_msgs::RangerLightCmd>(
      "/ranger_light_control", 5, &RangerROSMessenger::LightCmdCallback, this);


  // service server
  trigger_parking_server = nh_->advertiseService(
      "parking_service", &RangerROSMessenger::TriggerParkingService, this);
}

void RangerROSMessenger::PublishStateToROS() {
  current_time_ = ros::Time::now();

  static bool init_run = true;
  if (init_run) {
    last_time_ = current_time_;
    init_run = false;
    return;
  }

  auto state = robot_->GetRobotState();             // 从硬件读取状态
  auto actuator_state = robot_->GetActuatorState();

  // update odometry 里程计更新
  {
    double dt = (current_time_ - last_time_).toSec();
    UpdateOdometry(state.motion_state.linear_velocity,
                   state.motion_state.angular_velocity,
                   state.motion_state.steering_angle, dt);
    last_time_ = current_time_;
  }

  // publish system state
  {
    ranger_msgs::SystemState system_msg;
    system_msg.header.stamp = current_time_;
    system_msg.vehicle_state = state.system_state.vehicle_state;
    system_msg.control_mode = state.system_state.control_mode;
    system_msg.error_code = state.system_state.error_code;
    system_msg.battery_voltage = state.system_state.battery_voltage;
    system_msg.motion_mode = state.motion_mode_state.motion_mode;

    system_state_pub_.publish(system_msg);
  }

  {
    ranger_msgs::RsStatus rs_status_msgs;
    rs_status_msgs.header.stamp = current_time_;
    rs_status_msgs.stick_left_h =   state.rc_state.stick_left_h;
    rs_status_msgs.stick_left_v =   state.rc_state.stick_left_v;
    rs_status_msgs.stick_right_h =   state.rc_state.stick_right_h;
    rs_status_msgs.stick_right_v =   state.rc_state.stick_right_v;

    rs_status_msgs.swa = state.rc_state.swa;
    rs_status_msgs.swb = state.rc_state.swb;
    rs_status_msgs.swc = state.rc_state.swc;
    rs_status_msgs.swd = state.rc_state.swd;

    rs_status_msgs.var_a = state.rc_state.var_a;

    rs_state_pub_.publish(rs_status_msgs);
  }

  // publish motion mode
  {
    motion_mode_ = state.motion_mode_state.motion_mode;

    ranger_msgs::MotionState motion_msg;
    motion_msg.header.stamp = current_time_;
    motion_msg.motion_mode = state.motion_mode_state.motion_mode;

    motion_state_pub_.publish(motion_msg);
  }

  // publish actuator state
  {
    ROS_DEBUG_NAMED("feedback", "Angle_5:%f Angle_6:%f Angle_7:%f Angle_8:%f",
                    actuator_state.motor_angles.angle_5,
                    actuator_state.motor_angles.angle_6,
                    actuator_state.motor_angles.angle_7,
                    actuator_state.motor_angles.angle_8);
    ROS_DEBUG_NAMED("feedback", "speed_1:%f speed_2:%f speed_3:%f speed_4:%f",
                    actuator_state.motor_speeds.speed_1,
                    actuator_state.motor_speeds.speed_2,
                    actuator_state.motor_speeds.speed_3,
                    actuator_state.motor_speeds.speed_4);

    ranger_msgs::ActuatorStateArray actuator_msg;
    actuator_msg.header.stamp = current_time_;
    for (int i = 0; i < 8; i++) {
      ranger_msgs::DriverState driver_state_msg;
      driver_state_msg.driver_voltage =
          actuator_state.actuator_ls_state->driver_voltage;
      driver_state_msg.driver_temperature =
          actuator_state.actuator_ls_state->driver_temp;
      driver_state_msg.motor_temperature =
          actuator_state.actuator_ls_state->motor_temp;
      driver_state_msg.driver_state =
          actuator_state.actuator_ls_state->driver_state;

      ranger_msgs::MotorState motor_state_msg;
      motor_state_msg.rpm =
          actuator_state.actuator_hs_state->rpm;
      motor_state_msg.current =
          actuator_state.actuator_hs_state->current;
      motor_state_msg.pulse_count =
          actuator_state.actuator_hs_state->pulse_count;

      ranger_msgs::ActuatorState actuator_state_msg;
      actuator_state_msg.id = i;
      actuator_state_msg.driver = driver_state_msg;
      actuator_state_msg.motor = motor_state_msg;

      actuator_msg.states.push_back(actuator_state_msg);
    }

    actuator_state_pub_.publish(actuator_msg);
  }

  // publish BMS state
  {
    auto common_sensor_state = robot_->GetCommonSensorState();

    ranger_msgs::BatteryState batt_msg;
    batt_msg.header.stamp = current_time_;
    batt_msg.voltage = common_sensor_state.bms_basic_state.voltage;
    batt_msg.temperature = common_sensor_state.bms_basic_state.temperature;
    batt_msg.current = common_sensor_state.bms_basic_state.current;
    batt_msg.percentage = common_sensor_state.bms_basic_state.battery_soc;
    batt_msg.charge = std::numeric_limits<float>::quiet_NaN();
    batt_msg.capacity = std::numeric_limits<float>::quiet_NaN();
    batt_msg.design_capacity = std::numeric_limits<float>::quiet_NaN();
    batt_msg.power_supply_status =
        ranger_msgs::BatteryState::POWER_SUPPLY_STATUS_UNKNOWN;
    batt_msg.power_supply_health =
        ranger_msgs::BatteryState::POWER_SUPPLY_HEALTH_UNKNOWN;
    batt_msg.power_supply_technology =
        ranger_msgs::BatteryState::POWER_SUPPLY_TECHNOLOGY_LION;
    batt_msg.present = std::numeric_limits<uint8_t>::quiet_NaN();

    battery_state_pub_.publish(batt_msg);
  }
}

//里程计更新函数
void RangerROSMessenger::UpdateOdometry(double linear, double angular,
                                        double steering_angle, double dt) {
  // update odometry calculations 根据运动模式选择模型
  if (motion_mode_ == MotionState::MOTION_MODE_DUAL_ACKERMAN) {
    DualAckermanModel::state_type x = {position_x_, position_y_, theta_};
    DualAckermanModel::control_type u;
    u.v = linear;
    u.phi = steering_angle;

    // 数值积分更新位姿 xy theta_
    boost::numeric::odeint::integrate_const(
        boost::numeric::odeint::runge_kutta4<DualAckermanModel::state_type>(),
        DualAckermanModel(robot_params_.wheelbase, robot_params_.track, u), x,
        0.0, dt, (dt / 10.0));

    position_x_ = x[0];
    position_y_ = x[1];
    theta_ = x[2];
  } else if (motion_mode_ == MotionState::MOTION_MODE_PARALLEL ||
             motion_mode_ == MotionState::MOTION_MODE_SIDE_SLIP) {
    ParallelModel::state_type x = {position_x_, position_y_, theta_};
    ParallelModel::control_type u;
    u.v = linear;
    if (motion_mode_ == MotionState::MOTION_MODE_SIDE_SLIP) {
      u.phi = M_PI / 2.0;
    } else {
      u.phi = steering_angle;
    }
    boost::numeric::odeint::integrate_const(
        boost::numeric::odeint::runge_kutta4<ParallelModel::state_type>(),
        ParallelModel(u), x, 0.0, dt, (dt / 10.0));

    position_x_ = x[0];
    position_y_ = x[1];
    theta_ = x[2];
  } else if (motion_mode_ == MotionState::MOTION_MODE_SPINNING) {
    SpinningModel::state_type x = {position_x_, position_y_, theta_};
    SpinningModel::control_type u;
    u.w = angular;

    boost::numeric::odeint::integrate_const(
        boost::numeric::odeint::runge_kutta4<SpinningModel::state_type>(),
        SpinningModel(u), x, 0.0, dt, (dt / 10.0));

    position_x_ = x[0];
    position_y_ = x[1];
    theta_ = x[2];
  }


  // update odometry topics theta转换成四元数（将机器人的航向角（yaw）转换为四元数（Quaternion）的标准方法）
  geometry_msgs::Quaternion odom_quat = tf::createQuaternionMsgFromYaw(theta_);

  // ROS_INFO("Pose: %f, %f, %f", position_x_, position_y_, theta_ / 3.14 *
  // 180.0);

  // publish odometry and tf messages
  // 发布nav_msgs::Odometry格式的里程计消息
  nav_msgs::Odometry odom_msg;
  odom_msg.header.stamp = current_time_;
  odom_msg.header.frame_id = odom_frame_;
  odom_msg.child_frame_id = base_frame_;

  odom_msg.pose.pose.position.x = position_x_;
  odom_msg.pose.pose.position.y = position_y_;
  odom_msg.pose.pose.position.z = 0.0;
  odom_msg.pose.pose.orientation = odom_quat;

  // 设置位姿和角速度协方差矩阵
  odom_msg.pose.covariance = pose_covariance_;
  odom_msg.twist.covariance = twist_covariance_;
  // 在UpdateOdometry()中添加
  if (motion_mode_ == MotionState::MOTION_MODE_SPINNING) {
    // 旋转模式下方向不确定性更大
    pose_covariance_[35] = orientation_variance_ * 2.0; 
    twist_covariance_[35] = angular_velocity_variance_ * 1.5;
  } else {
    // 重置为默认值
    pose_covariance_[35] = orientation_variance_;
    twist_covariance_[35] = angular_velocity_variance_;
  }   

  if (motion_mode_ == MotionState::MOTION_MODE_DUAL_ACKERMAN) {
    odom_msg.twist.twist.linear.x = linear;
    odom_msg.twist.twist.linear.y = 0.0;
    if (steering_angle == 0) {
      odom_msg.twist.twist.angular.z = 0;
    } else {
      odom_msg.twist.twist.angular.z =
          (steering_angle / std::abs(steering_angle)) * 2 * linear /
          (robot_params_.wheelbase / std::abs(std::tan(steering_angle)) +
           robot_params_.track);
    }
  } else if (motion_mode_ == MotionState::MOTION_MODE_PARALLEL ||
             motion_mode_ == MotionState::MOTION_MODE_SIDE_SLIP) {
    double phi = steering_angle;

    if (motion_mode_ == MotionState::MOTION_MODE_SIDE_SLIP) {
      phi = M_PI / 2.0;
    }
    odom_msg.twist.twist.linear.x = linear * std::cos(phi);
    odom_msg.twist.twist.linear.y = linear * std::sin(phi);

    odom_msg.twist.twist.angular.z = 0;
  } else if (motion_mode_ == MotionState::MOTION_MODE_SPINNING) {
    odom_msg.twist.twist.linear.x = 0;
    odom_msg.twist.twist.linear.y = 0;
    odom_msg.twist.twist.angular.z = angular;
  }

  odom_pub_.publish(odom_msg);

  // 发布TF变换（若启用）
  if (publish_odom_tf_) {
    geometry_msgs::TransformStamped tf_msg;
    tf_msg.header.stamp = current_time_;
    tf_msg.header.frame_id = odom_frame_;
    tf_msg.child_frame_id = base_frame_;

    tf_msg.transform.translation.x = position_x_;
    tf_msg.transform.translation.y = position_y_;
    tf_msg.transform.translation.z = 0.0;
    tf_msg.transform.rotation = odom_quat;

    tf_broadcaster_.sendTransform(tf_msg);
  }
}


// 此回调函数是ROS节点订阅 /cmd_vel话题（类型为 geometry_msgs::Twist）的核心处理逻辑，
// 负责将上层发送的运动指令（线速度和角速度）转换为机器人底层硬件可执行的指令，并根据指令内容动态切换四种运动模式：
// ​​双阿克曼转向​​（MOTION_MODE_DUAL_ACKERMAN）：常规前轮转向模型
// ​​平行转向​​（MOTION_MODE_PARALLEL）：全向移动（如横向平移）
// ​​旋转模式​​（MOTION_MODE_SPINNING）：原地旋转
// ​侧滑模式​​（MOTION_MODE_SIDE_SLIP）：仅特定机型支持的纯横向移动
// min_turn_radius由机械结构决定（如轮距和轴距），防止转向机构超限损坏

// 速度控制回调函数
void RangerROSMessenger::TwistCmdCallback(const geometry_msgs::Twist::ConstPtr& msg) 
{
  double steer_cmd; //处理机器人速度控制命令的回调函数。这个变量用于存储计算出的转向角度值。
  double radius;    // 辅助计算转弯半径

  // analyze Twist msg and switch motion_mode
  // check for parking mode, only applicable to RangerMiniV2
  // 若处于停车模式且为V2机型，直接忽略指令
  if (parking_mode_ && robot_type_ == RangerSubType::kRangerMiniV2) {
    return;
  } 
  else if (msg->linear.y != 0)                                // 检测Y方向线速度（横向移动）
  {  
    if (msg->linear.x == 0.0 && robot_type_ == RangerSubType::kRangerMiniV1) {
      motion_mode_ = MotionState::MOTION_MODE_SIDE_SLIP;
      robot_->SetMotionMode(MotionState::MOTION_MODE_SIDE_SLIP);  // V1机型纯侧滑
    } 
    else {
      motion_mode_ = MotionState::MOTION_MODE_PARALLEL;           // 其他情况启用平行转向
      robot_->SetMotionMode(MotionState::MOTION_MODE_PARALLEL);
    }
  } 
  else {                                                        // 旋转模式判定​
    steer_cmd = CalculateSteeringAngle(*msg, radius);           // 通过函数计算转向角
    // Use minimum turn radius to switch between dual ackerman and spinning mode
    if (radius < robot_params_.min_turn_radius) {               // 低于最小转弯半径阈值V2是0.47644
      motion_mode_ = MotionState::MOTION_MODE_SPINNING;         // 切换旋转模式
      robot_->SetMotionMode(MotionState::MOTION_MODE_SPINNING);
    } else {
      motion_mode_ = MotionState::MOTION_MODE_DUAL_ACKERMAN;    // 否则用阿克曼转向
      robot_->SetMotionMode(MotionState::MOTION_MODE_DUAL_ACKERMAN);
    }
  }

  // 发送指令
  // send motion command to robot
  switch (motion_mode_) {
    case MotionState::MOTION_MODE_DUAL_ACKERMAN: {
      if (steer_cmd > robot_params_.max_steer_angle_ackermann) {
        steer_cmd = robot_params_.max_steer_angle_ackermann;
      }
      if (steer_cmd < -robot_params_.max_steer_angle_ackermann) {
        steer_cmd = -robot_params_.max_steer_angle_ackermann;
      }
      robot_->SetMotionCommand(msg->linear.x, steer_cmd);
      break;
    }
    case MotionState::MOTION_MODE_PARALLEL: {
      steer_cmd = atan(msg->linear.y / msg->linear.x);
      if (std::signbit(msg->linear.x)&&msg->linear.x == 0.0)
      {
        steer_cmd = -steer_cmd;
      }
      else
      {
        steer_cmd = steer_cmd;
      }
      
      if (steer_cmd > robot_params_.max_steer_angle_parallel) {
        steer_cmd = robot_params_.max_steer_angle_parallel;
      }
      if (steer_cmd < -robot_params_.max_steer_angle_parallel) {
        steer_cmd = -robot_params_.max_steer_angle_parallel;
      }
      double vel = msg->linear.x >= 0 ? 1.0 : -1.0;
      robot_->SetMotionCommand(vel * sqrt(msg->linear.x * msg->linear.x +
                                          msg->linear.y * msg->linear.y),
                               steer_cmd);
      break;
    }
    case MotionState::MOTION_MODE_SPINNING: {
      double a_v = msg->angular.z;
      if (a_v > robot_params_.max_angular_speed) {
        a_v = robot_params_.max_angular_speed;
      }
      if (a_v < -robot_params_.max_angular_speed) {
        a_v = -robot_params_.max_angular_speed;
      }
      robot_->SetMotionCommand(0.0, 0.0, a_v);
      break;
    }
    case MotionState::MOTION_MODE_SIDE_SLIP: {
      double l_v = msg->linear.y;
      if (l_v > robot_params_.max_linear_speed) {
        l_v = robot_params_.max_linear_speed;
      }
      if (l_v < -robot_params_.max_linear_speed) {
        l_v = -robot_params_.max_linear_speed;
      }
      robot_->SetMotionCommand(0.0, 0.0, l_v);
      break;
    }
  }
}

void RangerROSMessenger::LightCmdCallback(
    const ranger_msgs::RangerLightCmd::ConstPtr &msg)
{
    if (msg->enable_cmd_light_control)
    {
      LightCommandMessage cmd;

      switch (msg->front_mode)
      {
        case ranger_msgs::RangerLightCmd::LIGHT_CONST_OFF:
        {
          cmd.front_light.mode = CONST_OFF;
          break;
        }
        case ranger_msgs::RangerLightCmd::LIGHT_CONST_ON:
        {
          cmd.front_light.mode = CONST_ON;
          break;
        }
      }
      robot_->SetLightCommand(cmd.front_light.mode,0,cmd.front_light.mode,0);
    }
    else
    {
      robot_->DisableLightControl();
    }
}

// 用于计算阿克曼转向模型中的等效前轮转向角
// msg：ROS的 Twist消息，包含线速度（linear.x）和角速度（angular.z）
// radius（引用传递）：用于返回计算出的转弯半径（单位：米）
double RangerROSMessenger::CalculateSteeringAngle(geometry_msgs::Twist msg,
                                                  double& radius) {
  double linear = std::abs(msg.linear.x);   // 线速度绝对值（m/s）
  double angular = std::abs(msg.angular.z); // 角速度绝对值（rad/s）

  // Circular motion
  radius = linear / angular;   // 圆周运动半径公式：r = v / ω
  // 转向方向系数 k 确定转向方向（左转为正，右转为负）。angular.z与 linear.x​​同号,正向左转,​ 则 k=1。
  int k = (msg.angular.z * msg.linear.x) >= 0 ? 1.0 : -1.0;

  double l, w, phi_i;
  l = robot_params_.wheelbase;  // 轴距（前后轮距离）
  w = robot_params_.track;      // 轮距（左右轮距离）
  phi_i = atan((l / 2) / (radius - w / 2)); // 等效前轮转向角
  ROS_INFO("command linear: %f, steering_angle: %f", linear, k * phi_i);
  return k * phi_i;
}

// ROS服务（Service）的回调函数，用于控制机器人进入或退出停车模式（Parking Mode）。其核心逻辑是根据服务请求参数切换机器人的运动状态，并更新响应结果
bool RangerROSMessenger::TriggerParkingService(
    ranger_msgs::TriggerParkMode::Request& req,
    ranger_msgs::TriggerParkMode::Response& res) {
  // Call to trigger park mode
  if (req.TriggerParkedMode) {
    res.isParked = true;
    robot_->SetMotionCommand(0.0,
                             0.0);  // This functions needs to be invoked before
                                    // the parking mode can be triggered
    robot_->SetMotionMode(MotionState::MOTION_MODE_PARKING);
  } else {  // Call to release park mode
    res.isParked = false;
    robot_->SetMotionMode(MotionState::MOTION_MODE_DUAL_ACKERMAN);
    robot_->SetMotionCommand(
        0.0, 0.0);  // Setting the mode to dual Ackerman doesn't return the
                    // wheels to its original position, hence this function.
  }
  parking_mode_ = res.isParked;
  return true;
}
}  // namespace westonrobot
