#pragma once

#include <filesystem>
#include <string>

#include "AbstractRoguelikeTaskPlugin.h"

namespace asst
{
class PathfinderHunterTaskPlugin : public AbstractRoguelikeTaskPlugin
{
public:
    using AbstractRoguelikeTaskPlugin::AbstractRoguelikeTaskPlugin;
    virtual ~PathfinderHunterTaskPlugin() override = default;

    bool verify(AsstMsg msg, const json::value& details) const override;
    void reset_in_run_variables() override;

protected:
    bool _run() override;

private:
    void begin_run();
    void save_snapshot(const std::string& stage);
    void finish_run(const std::string& outcome, const std::string& final_stage = {});
    void append_statistics(const std::string& outcome) const;
    std::filesystem::path run_directory() const;

    int m_run_number = 0;
    int m_refresh_count = 0;
    bool m_shop_seen = false;
    bool m_active = false;
    bool m_finished = false;
    bool m_target_clicked = false;
    std::string m_run_directory_name;
    mutable std::string m_pending_task;
};
} // namespace asst
