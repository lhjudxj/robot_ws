#!/usr/bin/env python3

import rospy
from sensor_msgs.msg import LaserScan
import math
import numpy as np

def scan_callback(data):
    # 进行降采样处理
    downsampled_data = downsample_scan(data)
    
    # 发布降采样后的数据到 /scan_low 话题
    scan_low_pub.publish(downsampled_data)

def downsample_scan(scan_data):
    """
    修正后的角度过滤函数：
    1. 保留角度在 [-1.94, 1.94] 弧度范围内的数据
    2. 范围外的点设为 float('inf')（ROS标准）
    3. 更新消息的角度范围字段
    """
    ranges = np.array(scan_data.ranges)
    # 计算每个点的角度（向量化操作提升性能）
    angles = np.linspace(
        scan_data.angle_min,
        scan_data.angle_max,
        len(ranges)
    )
    
    # 修正1：正确过滤角度范围（原条件逻辑错误）
    mask = (angles >= -1.94) & (angles <= 1.94)
    
    # 修正2：用 inf 替代 NaN（ROS兼容性）
    filtered_ranges = np.where(mask, ranges, float('inf'))
    
    # 修正3：更新消息的角度范围字段
    scan_data.angle_min = -1.94
    scan_data.angle_max = 1.94
    scan_data.ranges = filtered_ranges.tolist()
    
    return scan_data

if __name__ == '__main__':
    rospy.init_node('scan_angle_filter')
    scan_sub = rospy.Subscriber('/scan', LaserScan, scan_callback)
    scan_low_pub = rospy.Publisher('/scan_low', LaserScan, queue_size=10)
    rospy.spin()