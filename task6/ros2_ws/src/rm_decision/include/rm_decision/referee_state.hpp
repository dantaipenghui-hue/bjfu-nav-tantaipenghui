#ifndef RM_DECISION__REFEREE_STATE_HPP_
#define RM_DECISION__REFEREE_STATE_HPP_

#include <mutex>

namespace rm_decision
{

/// 裁判系统状态快照（由订阅线程写入，行为树每帧读取）
struct RefereeSnapshot
{
  int hp{200};
  int max_hp{200};
  int ammo{300};
  bool game_started{false};
};

/// 线程安全的状态容器：订阅回调 update()，行为树 tick 时 get()
class RefereeState
{
public:
  void update(const RefereeSnapshot & snapshot)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    data_ = snapshot;
  }

  RefereeSnapshot get() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
  }

private:
  mutable std::mutex mutex_;
  RefereeSnapshot data_;
};

}  // namespace rm_decision

#endif  // RM_DECISION__REFEREE_STATE_HPP_
