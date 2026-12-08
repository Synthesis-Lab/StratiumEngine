#include "EditorHistory.hpp"

#include <utility>

namespace Stratium::Editor::Detail {

    void EditorHistory::Reset(EditorHistorySnapshot current)
    {
        m_current = std::move(current);
        m_undo.clear();
        m_redo.clear();
        m_pending_before.reset();
        m_pending_interaction = 0;
        m_history_bytes = 0;
    }

    bool EditorHistory::Record(
        EditorHistorySnapshot next, InteractionId interaction_id,
        std::string& error)
    {
        error.clear();
        if (next.scene.size() > MaximumSnapshotBytes) {
            error = "Scene snapshot exceeds the 64 MiB undo limit.";
            Reset(std::move(next));
            return false;
        }
        if (next.scene == m_current.scene) {
            m_current = std::move(next);
            return true;
        }

        if (m_pending_before &&
            m_pending_interaction == interaction_id &&
            interaction_id != 0) {
            m_current = std::move(next);
            return true;
        }
        CommitPending();
        ClearRedo();
        if (interaction_id != 0) {
            m_pending_before = m_current;
            m_pending_interaction = interaction_id;
            m_history_bytes += m_pending_before->scene.size();
            m_current = std::move(next);
            TrimHistory();
            return true;
        }

        PushUndo(std::move(m_current));
        m_current = std::move(next);
        TrimHistory();
        return true;
    }

    void EditorHistory::CommitPending()
    {
        if (!m_pending_before) {
            return;
        }
        m_history_bytes -= m_pending_before->scene.size();
        PushUndo(std::move(*m_pending_before));
        m_pending_before.reset();
        m_pending_interaction = 0;
        TrimHistory();
    }

    bool EditorHistory::Undo(EditorHistorySnapshot& restored)
    {
        CommitPending();
        if (m_undo.empty()) {
            return false;
        }
        auto previous = std::move(m_undo.back());
        m_undo.pop_back();
        m_history_bytes -= previous.scene.size();
        m_history_bytes += m_current.scene.size();
        m_redo.push_back(std::move(m_current));
        m_current = std::move(previous);
        restored = m_current;
        TrimHistory();
        return true;
    }

    bool EditorHistory::Redo(EditorHistorySnapshot& restored)
    {
        if (m_redo.empty()) {
            return false;
        }
        auto next = std::move(m_redo.back());
        m_redo.pop_back();
        m_history_bytes -= next.scene.size();
        m_history_bytes += m_current.scene.size();
        m_undo.push_back(std::move(m_current));
        m_current = std::move(next);
        restored = m_current;
        TrimHistory();
        return true;
    }

    bool EditorHistory::CanUndo() const noexcept
    {
        return m_pending_before.has_value() || !m_undo.empty();
    }

    bool EditorHistory::CanRedo() const noexcept
    {
        return !m_redo.empty();
    }

    const EditorHistorySnapshot& EditorHistory::Current() const noexcept
    {
        return m_current;
    }

    void EditorHistory::ClearRedo()
    {
        for (const auto& snapshot : m_redo) {
            m_history_bytes -= snapshot.scene.size();
        }
        m_redo.clear();
    }

    void EditorHistory::PushUndo(EditorHistorySnapshot snapshot)
    {
        m_history_bytes += snapshot.scene.size();
        m_undo.push_back(std::move(snapshot));
    }

    void EditorHistory::TrimHistory()
    {
        while (m_undo.size() + m_redo.size() > MaximumEntries ||
               m_history_bytes > MaximumHistoryBytes) {
            if (!m_undo.empty()) {
                m_history_bytes -= m_undo.front().scene.size();
                m_undo.pop_front();
            } else if (!m_redo.empty()) {
                m_history_bytes -= m_redo.front().scene.size();
                m_redo.pop_front();
            } else if (m_pending_before) {
                m_history_bytes -= m_pending_before->scene.size();
                m_pending_before.reset();
                m_pending_interaction = 0;
            } else {
                break;
            }
        }
    }

} // namespace Stratium::Editor::Detail
