#include <algorithm>
#include <array>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using NodeId = std::size_t;

struct Node {
    std::optional<NodeId> parent;
    std::string label;
};

class ExecutionTree {
public:
    NodeId add(std::optional<NodeId> parent, std::string label) {
        nodes_.push_back({parent, std::move(label)});
        return nodes_.size() - 1;
    }

    void show_active_path(NodeId current) const {
        std::vector<std::string_view> path;
        for (std::optional<NodeId> id = current; id; id = nodes_.at(*id).parent) {
            path.push_back(nodes_.at(*id).label);
        }
        std::reverse(path.begin(), path.end());

        std::cout << "  当前路径  ";
        for (std::size_t i = 0; i < path.size(); ++i) {
            if (i > 0) {
                std::cout << " → ";
            }
            std::cout << path[i];
        }
        std::cout << '\n';
    }

private:
    // 节点留在树里。裁剪只决定当前路径上有哪些节点。
    std::vector<Node> nodes_;
};

struct Order {
    std::string_view name;
    int subtotal_cents;
    int paid_cents;
    bool paid_visible_on_open;
};

struct OrderScreen {
    const Order& order;
    bool details_open;

    void expand_payment_details() { details_open = true; }

    std::optional<int> visible_paid_amount() const {
        if (!details_open) {
            return std::nullopt;
        }
        return order.paid_cents;
    }
};

struct ReadRecord {
    NodeId node;
    std::string_view order_name;
    bool expanded_details;
};

struct TaskVariables {
    std::vector<int> amounts_cents;
};

constexpr std::string_view kReadStepId = "read_paid";

std::string yuan(int cents) {
    std::ostringstream output;
    output << cents / 100 << '.' << std::setw(2) << std::setfill('0') << cents % 100;
    return output.str();
}

std::string amounts_text(const TaskVariables& variables) {
    std::string text = "[";
    for (std::size_t i = 0; i < variables.amounts_cents.size(); ++i) {
        if (i > 0) {
            text += ", ";
        }
        text += yuan(variables.amounts_cents[i]);
    }
    return text + ']';
}

int main() {
    const std::array<Order, 3> orders{{
        {"A / 周一午餐", 4600, 3800, false},
        {"B / 周三晚餐", 8000, 7100, false},
        {"C / 周五午餐", 5100, 4500, true},
    }};
    ExecutionTree tree;
    std::map<std::string_view, std::vector<ReadRecord>> history;
    TaskVariables variables;

    const NodeId root = tree.add(std::nullopt, "汇总实付金额");
    const NodeId loop = tree.add(root, "逐笔处理订单");
    int step = 0;

    for (const Order& order : orders) {
        const NodeId iteration = tree.add(loop, std::string(order.name));
        const NodeId open = tree.add(iteration, "打开订单");
        OrderScreen screen{order, order.paid_visible_on_open};

        std::cout << "\n第 " << ++step << " 步 · 打开订单 " << order.name << '\n';
        tree.show_active_path(open);
        std::cout << "  当前页面  商品小计 " << yuan(order.subtotal_cents) << " 元";
        if (const auto paid = screen.visible_paid_amount()) {
            std::cout << "，实付 " << yuan(*paid) << " 元\n";
        } else {
            std::cout << "，实付金额在付款明细内\n";
        }

        const NodeId read = tree.add(open, "读取实付金额");
        std::cout << "\n第 " << ++step << " 步 · 读取实付金额 [" << kReadStepId << "]\n";
        tree.show_active_path(read);

        // 这里的演示策略只取最近一次同步骤记录，并且在本次执行后才追加新记录。
        auto& prior_reads = history[kReadStepId];
        bool previous_used_expand = false;
        if (prior_reads.empty()) {
            std::cout << "  查找历史  首次执行，暂无同一步骤记录\n";
        } else {
            const ReadRecord& previous = prior_reads.back();
            previous_used_expand = previous.expanded_details;
            std::cout << "  查找历史  节点 #" << previous.node << "，" << previous.order_name
                      << (previous_used_expand ? " 曾展开付款明细\n" : " 直接读取了实付金额\n");
        }

        const bool needs_expand = !screen.visible_paid_amount().has_value();
        if (needs_expand) {
            std::cout << (previous_used_expand ? "  当前操作  沿用历史操作，展开当前订单的付款明细\n"
                                              : "  当前操作  根据当前页面展开付款明细\n");
            screen.expand_payment_details();
        } else {
            std::cout << "  当前操作  当前订单已展示实付金额，直接读取\n";
        }
        const int current_paid = screen.visible_paid_amount().value();
        std::cout << "  当前读数  " << yuan(current_paid) << " 元\n";
        prior_reads.push_back({read, order.name, needs_expand});

        const NodeId save = tree.add(read, "追加到金额变量");
        std::cout << "\n第 " << ++step << " 步 · 保存本次读数\n";
        tree.show_active_path(save);
        std::cout << "  金额变量  " << amounts_text(variables) << " → ";
        variables.amounts_cents.push_back(current_paid);
        std::cout << amounts_text(variables) << " 元\n";
    }

    const NodeId summarize = tree.add(loop, "计算总额");
    std::cout << "\n第 " << ++step << " 步 · 计算总额\n";
    tree.show_active_path(summarize);
    const int total = std::accumulate(variables.amounts_cents.begin(),
                                      variables.amounts_cents.end(), 0);
    std::cout << "  读取变量  " << amounts_text(variables) << " 元\n"
              << "  AI 回复   三笔外卖订单共实付 " << yuan(total) << " 元。\n";
}
