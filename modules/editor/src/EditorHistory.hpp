#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace Stratium::Editor::Detail {

    struct EditorHistorySnapshot {
        static constexpr std::size_t NoSelection = static_cast<std::size_t>(-1);

        std::string scene;
        std::size_t selected_entity_index = NoSelection;
    };

    class EditorHistory {
    public:
        using InteractionId = std::uint64_t;

        void Reset(EditorHistorySnapshot current);
        bool Record(
            EditorHistorySnapshot next, InteractionId interaction_id,
            std::string& error);
        void CommitPending();
        bool Undo(EditorHistorySnapshot& restored);
        bool Redo(EditorHistorySnapshot& restored);

        bool CanUndo() const noexcept;
        bool CanRedo() const noexcept;
        const EditorHistorySnapshot& Current() const noexcept;

    private:
        static constexpr std::size_t MaximumEntries = 64;
        static constexpr std::size_t MaximumSnapshotBytes = 64u * 1024u * 1024u;
        static constexpr std::size_t MaximumHistoryBytes = 128u * 1024u * 1024u;

        void ClearRedo();
        void PushUndo(EditorHistorySnapshot snapshot);
        void TrimHistory();

        EditorHistorySnapshot m_current;
        std::deque<EditorHistorySnapshot> m_undo;
        std::deque<EditorHistorySnapshot> m_redo;
        std::optional<EditorHistorySnapshot> m_pending_before;
        InteractionId m_pending_interaction = 0;
        std::size_t m_history_bytes = 0;
    };

} // namespace Stratium::Editor::Detail
