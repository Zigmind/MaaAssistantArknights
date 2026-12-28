#include "PathfinderHunterTaskPlugin.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string_view>
#include <utility>

#include "Task/ProcessTask.h"
#include "Utils/Logger.hpp"

namespace
{
constexpr std::string_view TargetItem = "指路鳞";
constexpr std::string_view TraderEnterTask = "Roguelike@StageTraderEnter";
constexpr std::string_view RefreshCompleteTask = "Roguelike@StageTraderRefreshWithDiceDoubleConfirm";
constexpr std::string_view SpecialShoppingTask = "Roguelike@StageTraderSpecialShoppingAfterRefresh";
constexpr std::string_view ShoppingTask = "Roguelike@TraderRandomShopping";
constexpr std::string_view ShoppingConfirmTask = "Roguelike@TraderRandomShoppingConfirm";
}

bool asst::PathfinderHunterTaskPlugin::verify(AsstMsg msg, const json::value& details) const
{
    if (m_config->get_theme() != RoguelikeTheme::Mizuki ||
        m_config->get_mode() != RoguelikeMode::PathfinderHunter ||
        details.get("subtask", std::string()) != "ProcessTask") {
        return false;
    }

    const std::string task = details.get("details", "task", "");
    if (msg == AsstMsg::SubTaskCompleted && task.ends_with(TraderEnterTask) && !m_shop_seen) {
        m_pending_task = "initial";
        return true;
    }
    if (msg == AsstMsg::SubTaskCompleted && task.ends_with(RefreshCompleteTask) && m_shop_seen && !m_finished) {
        m_pending_task = "refresh";
        return true;
    }
    if (msg == AsstMsg::SubTaskCompleted && task.ends_with(SpecialShoppingTask) && m_shop_seen && !m_finished) {
        m_pending_task = "target_clicked";
        return true;
    }
    if (msg == AsstMsg::SubTaskStart && task.ends_with(ShoppingTask) && m_shop_seen && !m_finished) {
        m_pending_task = "check";
        return true;
    }
    if (msg == AsstMsg::SubTaskCompleted && task.ends_with(ShoppingConfirmTask) && m_shop_seen && !m_finished) {
        m_pending_task = "purchased";
        return true;
    }
    return false;
}

void asst::PathfinderHunterTaskPlugin::reset_in_run_variables()
{
    if (m_active && !m_finished) {
        append_statistics("interrupted");
    }
    m_refresh_count = 0;
    m_shop_seen = false;
    m_active = false;
    m_finished = false;
    m_target_clicked = false;
    m_pending_task.clear();
    begin_run();
}

void asst::PathfinderHunterTaskPlugin::begin_run()
{
    const auto root = utils::path("debug") / "PathfinderHunter";
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    if (ec) {
        Log.error("PathfinderHunter: cannot create output directory", root.string(), ec.message());
        return;
    }

    for (m_run_number = 1; ; ++m_run_number) {
        std::ostringstream name;
        name << "run_" << std::setw(4) << std::setfill('0') << m_run_number;
        if (!std::filesystem::exists(root / name.str())) {
            m_run_directory_name = name.str();
            break;
        }
    }

    std::filesystem::create_directories(root / m_run_directory_name, ec);
    if (ec) {
        Log.error("PathfinderHunter: cannot create run directory", ec.message());
        return;
    }
    m_active = true;
}

std::filesystem::path asst::PathfinderHunterTaskPlugin::run_directory() const
{
    return utils::path("debug") / "PathfinderHunter" / m_run_directory_name;
}

void asst::PathfinderHunterTaskPlugin::save_snapshot(const std::string& stage)
{
    if (!m_active) {
        return;
    }
    // save_img creates a unique debug image in the stage-specific directory; no prior run is overwritten.
    const auto directory = run_directory() / stage;
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec || !save_img(directory, false, false)) {
        Log.error("PathfinderHunter: failed to save screenshot", directory.string());
    }
}

void asst::PathfinderHunterTaskPlugin::append_statistics(const std::string& outcome) const
{
    if (!m_active) {
        return;
    }

    const auto root = utils::path("debug") / "PathfinderHunter";
    const auto file_path = root / "statistics.csv";
    const bool new_file = !std::filesystem::exists(file_path);
    std::ofstream file(file_path, std::ios::app);
    if (!file) {
        Log.error("PathfinderHunter: cannot append statistics", file_path.string());
        return;
    }
    if (new_file) {
        file << "run,timestamp,outcome,refresh_count\n";
    }

    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local_time {};
#ifdef _WIN32
    localtime_s(&local_time, &now);
#else
    localtime_r(&now, &local_time);
#endif
    file << m_run_number << ",\"" << std::put_time(&local_time, "%Y-%m-%d %H:%M:%S") << "\","
         << outcome << "," << m_refresh_count << "\n";
}

void asst::PathfinderHunterTaskPlugin::finish_run(const std::string& outcome, const std::string& final_stage)
{
    if (m_finished) {
        return;
    }
    if (!final_stage.empty()) {
        save_snapshot(final_stage);
    }

    const auto result_path = run_directory() / "result.json";
    std::ofstream result(result_path, std::ios::trunc);
    if (result) {
        result << "{\n"
               << "  \"run\": " << m_run_number << ",\n"
               << "  \"outcome\": \"" << outcome << "\",\n"
               << "  \"refresh_count\": " << m_refresh_count << "\n"
               << "}\n";
    }
    append_statistics(outcome);
    m_finished = true;
}

bool asst::PathfinderHunterTaskPlugin::_run()
{
    const std::string task = std::exchange(m_pending_task, {});
    if (task == "initial") {
        m_shop_seen = true;
        save_snapshot("01_shop_initial");
        return true;
    }
    if (task == "refresh") {
        ++m_refresh_count;
        std::ostringstream stage;
        stage << "refresh_" << std::setw(2) << std::setfill('0') << m_refresh_count;
        save_snapshot(stage.str());
        return true;
    }
    if (task == "target_clicked") {
        m_target_clicked = true;
        save_snapshot("target_clicked");
        return true;
    }
    if (task == "check") {
        const auto& collections = m_config->status().collections;
        const bool found = m_target_clicked || std::ranges::find(collections, TargetItem) != collections.end();
        if (found) {
            return true; // The purchase confirmation callback will finish the run.
        }

        finish_run("not_found", "final_before_abandon");
        ProcessTask(*this, { m_config->get_theme() + "@Roguelike@ExitThenAbandon" }).run();
        return true;
    }
    if (task == "purchased") {
        const auto& collections = m_config->status().collections;
        if (m_target_clicked || std::ranges::find(collections, TargetItem) != collections.end()) {
            finish_run("found", "target_found");
            m_task_ptr->set_enable(false);
        }
        return true;
    }
    return true;
}
