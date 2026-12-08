#include "EditorHistory.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>

namespace {

    using Stratium::Editor::Detail::EditorHistory;
    using Stratium::Editor::Detail::EditorHistorySnapshot;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    EditorHistorySnapshot Snapshot(
        std::string scene, std::size_t selected = EditorHistorySnapshot::NoSelection)
    {
        return {std::move(scene), selected};
    }

    void TestUndoRedoAndBranchInvalidation()
    {
        EditorHistory history;
        history.Reset(Snapshot("scene-0", 0));
        std::string error;
        Check(history.Record(Snapshot("scene-1", 1), 0, error),
            "discrete edit should be recorded");
        Check(history.Record(Snapshot("scene-2", 2), 0, error),
            "second edit should be recorded");

        EditorHistorySnapshot restored;
        Check(history.Undo(restored) && restored.scene == "scene-1" &&
                  restored.selected_entity_index == 1,
            "undo should restore the previous scene and selection");
        Check(history.CanRedo(), "undo should enable redo");
        Check(history.Record(Snapshot("branch", 3), 0, error),
            "new edit after undo should be recorded");
        Check(!history.CanRedo(), "new edit should discard the redo branch");
        Check(history.Undo(restored) && restored.scene == "scene-1",
            "undo should restore the branch point");
    }

    void TestContinuousInteractionCoalesces()
    {
        EditorHistory history;
        history.Reset(Snapshot("before", 4));
        std::string error;
        Check(history.Record(Snapshot("drag-1", 4), 17, error),
            "first drag update should start an undo transaction");
        Check(history.Record(Snapshot("drag-2", 4), 17, error),
            "later updates from the same control should coalesce");
        history.CommitPending();

        EditorHistorySnapshot restored;
        Check(history.Undo(restored) && restored.scene == "before",
            "one undo should revert the complete drag");
        Check(history.Redo(restored) && restored.scene == "drag-2",
            "redo should restore the final drag value");
    }

    void TestSceneResetClearsHistory()
    {
        EditorHistory history;
        history.Reset(Snapshot("old-scene"));
        std::string error;
        history.Record(Snapshot("edited-old-scene"), 0, error);
        history.Reset(Snapshot("new-scene"));
        Check(!history.CanUndo() && !history.CanRedo(),
            "resetting history should isolate scene boundaries");
    }

} // namespace

int main()
{
    TestUndoRedoAndBranchInvalidation();
    TestContinuousInteractionCoalesces();
    TestSceneResetClearsHistory();
    std::cout << "Editor history tests passed.\n";
    return EXIT_SUCCESS;
}
