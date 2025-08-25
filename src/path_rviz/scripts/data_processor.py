
import pandas as pd
import matplotlib.pyplot as plt

# 加载轨迹数据
odom = pd.read_csv('../path_data/odom_path.csv')
amcl = pd.read_csv('../path_data/amcl_path.csv')
# 加载导航点数据
# odom_point = pd.read_csv('../path_data/odom.csv')
# amcl_point = pd.read_csv('../path_data/amcl.csv')

# 创建对比图
plt.figure(figsize=(10, 6))

# 绘制路径
plt.plot(odom.x, odom.y, 'b-', label='Odom Path', zorder=1)
plt.plot(amcl.x, amcl.y, 'r--', label='AMCL Path', zorder=1)

# 添加四个关键点标记
waypoints = [(2.0, 0.0), (2.0, 2.0), (0.0, 2.0), (0, 0)]
for i, (x, y) in enumerate(waypoints, start=1):
    plt.scatter(x, y, s=80, color='lime', edgecolor='k', 
                zorder=5, label='Waypoints' if i == 1 else "")
    plt.annotate(f'WP{i}', xy=(x, y), 
                 xytext=(x + 0.3, y + 0.3),
                 arrowprops=dict(arrowstyle='->', color='green', alpha=0.7),
                 fontsize=9)

# 标记起点和终点（修改了AMCL End位置）
def add_markers(df, color, label_prefix):
        
    # 标记终点 - 特别处理AMCL的标签位置
    plt.scatter(df.x.iloc[-1], df.y.iloc[-1], s=80, color=color, marker='s', edgecolors='k', zorder=3)
    
    # 只有AMCL End需要特殊上移
    if label_prefix == 'AMCL':
        plt.annotate(f'{label_prefix} End', 
                     xy=(df.x.iloc[-1], df.y.iloc[-1]),
                     # 关键修改：Y方向偏移量增加（向上移动）
                     xytext=(df.x.iloc[-1] - 0.6, df.y.iloc[-1] + 0.3),  
                     arrowprops=dict(arrowstyle='->', color=color, alpha=0.7),
                     fontsize=9)
    else:
        plt.annotate(f'{label_prefix} End', 
                     xy=(df.x.iloc[-1], df.y.iloc[-1]),
                     xytext=(df.x.iloc[-1] - 0.8, df.y.iloc[-1] - 0.2), 
                     arrowprops=dict(arrowstyle='->', color=color, alpha=0.7),
                     fontsize=9)

# 为两条路径添加标记
add_markers(odom, 'blue', 'Odom')
add_markers(amcl, 'red', 'AMCL')  # AMCL End将被单独处理

# 添加图例和保存
plt.legend(loc='best')
plt.grid(alpha=0.3)
plt.xlabel('X Position')
plt.ylabel('Y Position')
plt.title('Odom vs AMCL Path Comparison')

# 设置坐标轴范围匹配原图描述

plt.savefig('path_comparisons.png', dpi=300, bbox_inches='tight')
plt.show()