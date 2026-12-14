// 哨兵决策行为树主程序：加载 XML、每帧 tick、终端注入血量/弹量
#include <behaviortree_cpp/bt_factory.h>
#include <behaviortree_cpp/xml_parsing.h>

#include <sys/select.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "sentry_nodes.h"

namespace
{

struct Options
{
  std::string tree_file = "config/sentry_decision.xml";
  int tick_ms = 50;
  bool auto_mode = false;
  bool print_models = false;
};

void printHelp()
{
  std::cout <<
      "\n可用命令：\n"
      "  start             比赛开始（哨兵进入赛中决策）\n"
      "  end               比赛结束（回到未开赛待命）\n"
      "  hp <0-200>        直接设置血量\n"
      "  ammo <0-300>      直接设置弹量\n"
      "  hit [伤害]        模拟一次受击，默认 20\n"
      "  auto [on|off]     开关自动模拟（每 2s 扣血 / 每 1s 耗弹）\n"
      "  status            打印当前血量/弹量/比赛状态\n"
      "  help              打印本帮助\n"
      "  quit              退出\n" << std::endl;
}

bool readLineAvailable(std::string& line)
{
  fd_set read_fds;
  FD_ZERO(&read_fds);
  FD_SET(STDIN_FILENO, &read_fds);
  timeval timeout{0, 0};
  const int ready = ::select(STDIN_FILENO + 1, &read_fds, nullptr, nullptr, &timeout);
  if (ready > 0 && FD_ISSET(STDIN_FILENO, &read_fds))
  {
    return static_cast<bool>(std::getline(std::cin, line));
  }
  return false;
}

// 找出当前处于 RUNNING 的动作节点，用来直观展示“行为树正在执行哪个分支”
std::vector<std::string> runningActions(BT::Tree& tree)
{
  std::vector<std::string> names;
  for(const auto& subtree : tree.subtrees)
  {
    for(const auto& node : subtree->nodes)
    {
      if(node->type() == BT::NodeType::ACTION && node->status() == BT::NodeStatus::RUNNING)
      {
        names.push_back(node->name());
      }
    }
  }
  return names;
}

std::string join(const std::vector<std::string>& items)
{
  std::string out;
  for(size_t i = 0; i < items.size(); ++i)
  {
    if(i)
      out += " + ";
    out += items[i];
  }
  return out.empty() ? "（无，等待下一帧）" : out;
}

struct Snapshot
{
  int hp = -1;
  int ammo = -1;
  bool started = false;
  bool valid = false;
};

void printState(const sentry::GameState& state, Snapshot& last)
{
  const int hp = state.hp.load();
  const int ammo = state.ammo.load();
  const bool started = state.game_started.load();
  if(last.valid && last.hp == hp && last.ammo == ammo && last.started == started)
  {
    return;
  }
  // 终端命令直接改 GameState，黑板要等 RefereeMockNode 下一帧才更新，
  // 这里的打印只用于人眼观察，不参与决策。
  std::ostringstream oss;
  oss << "HP " << hp << "/" << sentry::GameState::kMaxHp << " | 弹量 " << ammo << "/"
      << sentry::GameState::kMaxAmmo << " | 比赛 " << (started ? "进行中" : "未开始");
  sentry::logLine("状态", oss.str());
  last.hp = hp;
  last.ammo = ammo;
  last.started = started;
  last.valid = true;
}

int parseInt(const std::string& text, int fallback)
{
  try
  {
    return std::stoi(text);
  }
  catch(...)
  {
    return fallback;
  }
}

}  // namespace

int main(int argc, char** argv)
{
  Options opt;
  for(int i = 1; i < argc; ++i)
  {
    const std::string arg = argv[i];
    if(arg == "--tree" && i + 1 < argc)
    {
      opt.tree_file = argv[++i];
    }
    else if(arg == "--tick-ms" && i + 1 < argc)
    {
      opt.tick_ms = std::max(10, parseInt(argv[++i], 50));
    }
    else if(arg == "--auto")
    {
      opt.auto_mode = true;
    }
    else if(arg == "--print-models")
    {
      opt.print_models = true;
    }
    else if(arg == "-h" || arg == "--help")
    {
      printHelp();
      return 0;
    }
    else
    {
      std::cerr << "未知参数: " << arg << "\n";
      return 1;
    }
  }

  auto state = std::make_shared<sentry::GameState>();

  BT::BehaviorTreeFactory factory;
  factory.registerNodeType<sentry::IsGameStarted>("IsGameStarted");
  factory.registerNodeType<sentry::IsHpLow>("IsHpLow");
  factory.registerNodeType<sentry::HasEnoughAmmo>("HasEnoughAmmo");
  factory.registerBuilder<sentry::RefereeMockNode>(
      "RefereeMockNode", [state](const std::string& name, const BT::NodeConfig& config) {
        return std::make_unique<sentry::RefereeMockNode>(name, config, state);
      });
  factory.registerBuilder<sentry::GoToSupply>(
      "GoToSupply", [state](const std::string& name, const BT::NodeConfig& config) {
        return std::make_unique<sentry::GoToSupply>(name, config, state, "前往补给区", 4.0);
      });
  factory.registerBuilder<sentry::PatrolCenter>(
      "PatrolCenter", [state](const std::string& name, const BT::NodeConfig& config) {
        return std::make_unique<sentry::PatrolCenter>(name, config, state, "巡逻中心区域", 6.0);
      });
  factory.registerBuilder<sentry::DefendBase>(
      "DefendBase", [state](const std::string& name, const BT::NodeConfig& config) {
        return std::make_unique<sentry::DefendBase>(name, config, state, "退回基地防守", 5.0);
      });

  if(opt.print_models)
  {
    // 导出 <TreeNodesModel>，让 Groot2 认识自定义节点的类型、端口与描述
    std::cout << BT::writeTreeNodesModelXML(factory) << std::endl;
    return 0;
  }

  BT::Tree tree;
  try
  {
    tree = factory.createTreeFromFile(opt.tree_file);
  }
  catch(const std::exception& e)
  {
    std::cerr << "加载行为树失败: " << e.what() << "\n";
    return 1;
  }

  auto blackboard = tree.rootBlackboard();
  blackboard->set("hp", sentry::GameState::kMaxHp);
  blackboard->set("ammo", sentry::GameState::kMaxAmmo);
  blackboard->set("game_started", false);

  std::cout << "=== RM 哨兵决策行为树（BehaviorTree.CPP v4）===" << std::endl;
  std::cout << "行为树文件: " << opt.tree_file << "，tick: " << opt.tick_ms << " ms\n";
  std::cout << "初始状态：未开赛，HP " << state->hp.load() << "/" << sentry::GameState::kMaxHp
            << "，弹量 " << state->ammo.load() << "/" << sentry::GameState::kMaxAmmo << "\n";
  printHelp();

  Snapshot last_state;
  printState(*state, last_state);

  auto sim_clock = std::chrono::steady_clock::now();
  double next_auto_hit = 2.0;
  double next_auto_ammo = 1.0;
  bool auto_mode = opt.auto_mode;

  auto last_actions = std::vector<std::string>{};
  auto next_tick = std::chrono::steady_clock::now();
  bool running = true;

  while(running)
  {
    const double elapsed = sentry::secondsSince(sim_clock);

    std::string line;
    while(readLineAvailable(line))
    {
      std::istringstream iss(line);
      std::string cmd;
      iss >> cmd;
      if(cmd.empty())
      {
        continue;
      }
      if(cmd == "quit" || cmd == "q")
      {
        running = false;
        break;
      }
      else if(cmd == "start")
      {
        state->game_started = true;
        sentry::logLine("命令", "比赛开始");
      }
      else if(cmd == "end")
      {
        state->game_started = false;
        sentry::logLine("命令", "比赛结束，哨兵回到待命");
      }
      else if(cmd == "hp")
      {
        int value = 0;
        iss >> value;
        state->hp = std::clamp(value, 0, sentry::GameState::kMaxHp);
        sentry::logLine("命令", "设置血量 -> " + std::to_string(state->hp.load()));
      }
      else if(cmd == "ammo")
      {
        int value = 0;
        iss >> value;
        state->ammo = std::clamp(value, 0, sentry::GameState::kMaxAmmo);
        sentry::logLine("命令", "设置弹量 -> " + std::to_string(state->ammo.load()));
      }
      else if(cmd == "hit")
      {
        int damage = 20;
        if(!(iss >> damage))
        {
          damage = 20;
        }
        state->pending_damage += std::max(0, damage);
        sentry::logLine("命令", "模拟受击 " + std::to_string(damage) + " HP");
      }
      else if(cmd == "auto")
      {
        std::string arg;
        iss >> arg;
        auto_mode = arg.empty() ? !auto_mode : (arg == "on");
        sentry::logLine("命令", std::string("自动模拟已") + (auto_mode ? "开启" : "关闭"));
      }
      else if(cmd == "status")
      {
        last_state.valid = false;
      }
      else if(cmd == "help")
      {
        printHelp();
      }
      else
      {
        sentry::logLine("命令", "未知命令: " + cmd + "（输入 help 查看）");
      }
      printState(*state, last_state);
    }

    if(!running)
    {
      break;
    }

    if(auto_mode && state->game_started.load())
    {
      if(elapsed >= next_auto_hit)
      {
        state->pending_damage += 15;
        sentry::logLine("裁判", "自动模拟：哨兵被命中 -15 HP");
        next_auto_hit += 2.0;
      }
      if(elapsed >= next_auto_ammo)
      {
        const int ammo = std::max(0, state->ammo.load() - 20);
        state->ammo = ammo;
        sentry::logLine("裁判", "自动模拟：射击消耗 -20 发，剩余 " + std::to_string(ammo));
        next_auto_ammo += 1.0;
      }
    }

    tree.tickOnce();

    auto actions = runningActions(tree);
    if(actions != last_actions)
    {
      sentry::logLine("决策", "当前执行节点：" + join(actions));
      last_actions = actions;
    }
    printState(*state, last_state);

    next_tick += std::chrono::milliseconds(opt.tick_ms);
    std::this_thread::sleep_until(next_tick);
  }

  tree.haltTree();
  std::cout << "\n=== 退出 ===\n";
  std::cout << "补给次数: " << state->supply_visits.load() << "，最终 HP " << state->hp.load()
            << "，弹量 " << state->ammo.load() << std::endl;
  return 0;
}
