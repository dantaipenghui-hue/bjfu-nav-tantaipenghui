std_msgs/Header header

# 机器人 ID
uint8 robot_id

# 比赛阶段，对齐 RM 裁判系统 game_progress 字段
# 0 未开始 4 比赛中 5 结算
uint8 game_progress

# 当前血量 / 最大血量
uint16 current_hp
uint16 max_hp

# 17mm 弹丸剩余发弹量
uint16 remaining_ammo
