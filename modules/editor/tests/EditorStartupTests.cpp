#include "EditorStartup.hpp"

#include <cstdlib>
#include <iostream>

int main()
{
    using Stratium::Editor::Detail::initial_startup_view;
    using Stratium::Editor::Detail::project_window_title;
    using Stratium::Editor::Detail::startup_view;

    if (initial_startup_view() != startup_view::project_hub) {
        std::cerr << "Editor should start in the project hub.\n";
        return EXIT_FAILURE;
    }
    if (project_window_title({}, {}) != "Stratium Engine") {
        std::cerr << "No-project window title is incorrect.\n";
        return EXIT_FAILURE;
    }
    if (project_window_title("Demo", "scenes/main.stratium") !=
        "main - Demo - Stratium Engine") {
        std::cerr << "Project window title is incorrect.\n";
        return EXIT_FAILURE;
    }
    if (project_window_title("Demo", {}) != "Demo - Stratium Engine") {
        std::cerr << "Project-only window title is incorrect.\n";
        return EXIT_FAILURE;
    }
    std::cout << "Editor startup and title tests passed.\n";
    return EXIT_SUCCESS;
}
