#include <array>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

constexpr std::string_view kReadStepId = "read_paid";

struct Order {
    std::string_view id;
    int paid_cents;
    bool paid_visible_on_open;
};

constexpr std::array<Order, 3> kOrders{{
    {"A", 3800, false},
    {"B", 7100, false},
    {"C", 4500, true},
}};

struct ReadRecord {
    std::string_view order_id;
    bool expanded_details;
    std::optional<int> paid_cents;
};

using History = std::map<std::string_view, std::vector<ReadRecord>>;

enum class Source { variables, latest_record, all_records };

struct Trial {
    std::string_view label;
    Source source;
    bool store_amount_in_history;
};

std::string yuan(int cents) {
    std::ostringstream output;
    output << cents / 100 << '.' << std::setw(2) << std::setfill('0') << cents % 100;
    return output.str();
}

using RecoveredAmounts = std::map<std::string_view, int>;

RecoveredAmounts retrieve_amounts(const History& history, Source source) {
    // 汇总是另一个步骤。这里明确请求读取 read_paid 的历史。
    const auto found = history.find(kReadStepId);
    if (found == history.end()) {
        return {};
    }
    const auto& records = found->second;
    RecoveredAmounts result;
    auto record_amount = [&result](const ReadRecord& record) {
        if (record.paid_cents) {
            result.insert_or_assign(record.order_id, *record.paid_cents);
        }
    };
    if (source == Source::latest_record) {
        if (!records.empty()) {
            record_amount(records.back());
        }
    } else {
        for (const auto& record : records) {
            record_amount(record);
        }
    }
    return result;
}

void run_trial(const Trial& trial) {
    History history;
    std::optional<RecoveredAmounts> variables;
    if (trial.source == Source::variables) {
        variables.emplace();
    }

    for (const auto& order : kOrders) {
        // 与原演示相同：实付已显示时直接读，否则展开付款明细。
        const bool expanded = !order.paid_visible_on_open;
        const int current_paid = order.paid_cents;
        history[kReadStepId].push_back({
            order.id, expanded,
            trial.store_amount_in_history ? std::optional<int>{current_paid} : std::nullopt,
        });
        if (variables) {
            variables->insert_or_assign(order.id, current_paid);
        }
    }

    const auto recovered = variables ? *variables : retrieve_amounts(history, trial.source);
    std::cout << trial.label << '\n';
    std::cout << "  找回金额  ";
    int total_cents = 0;
    bool complete = true;
    for (const auto& order : kOrders) {
        std::cout << order.id << '=';
        const auto amount = recovered.find(order.id);
        if (amount == recovered.end()) {
            complete = false;
            std::cout << "缺失  ";
        } else {
            total_cents += amount->second;
            std::cout << yuan(amount->second) << " 元  ";
        }
    }
    std::cout << "\n  总额      ";
    if (complete) {
        std::cout << yuan(total_cents) << " 元\n\n";
    } else {
        std::cout << "无法确定（三笔实付金额未收齐）\n\n";
    }
}

int main() {
    const std::array<Trial, 4> trials{{
        {"1. 对照组：保存金额变量", Source::variables, false},
        {"2. 无变量，查最近一条；历史只存操作", Source::latest_record, false},
        {"3. 无变量，查最近一条；历史也存金额", Source::latest_record, true},
        {"4. 无变量，查全部读数；历史也存金额", Source::all_records, true},
    }};
    for (const auto& trial : trials) {
        run_trial(trial);
    }
}
