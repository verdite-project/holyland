// The question before a save with missing mods is loaded (port/include/port/load_question.h).
#include <atomic>
#include <cstdio>
#include <string>
#include <thread>

#include <SDL3/SDL.h>

#include "port/load_question.h"
extern "C" {
#include "port/own_text.h"
#include "port/settings.h"
}

namespace {

std::atomic<PortLoadAnswer> answer{PORT_LOAD_NOT_ASKED};

void show(std::string title, std::string message, std::string load, std::string back) { // a thread of its own
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, PORT_LOAD_BACK, back.c_str()},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, PORT_LOAD_ANYWAY, load.c_str()},
    };
    SDL_MessageBoxData box{};
    box.flags = SDL_MESSAGEBOX_WARNING | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
    box.title = title.c_str();
    box.message = message.c_str();
    box.numbuttons = (int)(sizeof(buttons) / sizeof(buttons[0]));
    box.buttons = buttons;
    int chosen = PORT_LOAD_BACK;
    if (!SDL_ShowMessageBox(&box, &chosen)) {
        std::fprintf(stderr, "[saves] no pop-up (%s): loaded without the mods\n", SDL_GetError());
        chosen = PORT_LOAD_ANYWAY;
    }
    answer = chosen == PORT_LOAD_ANYWAY ? PORT_LOAD_ANYWAY : PORT_LOAD_BACK; // (closed: -1)
}

} // namespace

void port_load_question_ask(PortModSectionState state) {
    std::string message =
        state == PORT_MOD_SECTION_UNREAD
            ? port_own_text("This save was made by a newer Holyland. What mods added to it cannot be used here, but "
                            "stays in the save.")
            : port_own_format("This save uses mods that are not on: %s. What they added stays in the save, and is back "
                              "once they are on again.", port_mod_section_missing());
    std::fprintf(stderr, "[saves] %s\n", message.c_str());
    if (!port_settings_active()) {
        answer = PORT_LOAD_ANYWAY;
        return;
    }
    answer = PORT_LOAD_WAITING;
    std::thread(show, std::string(port_own_text("Missing Mods")), std::move(message),
                std::string(port_own_text("Load Without Them")), std::string(port_own_text("Back")))
        .detach();
}

PortLoadAnswer port_load_question_answer(void) {
    PortLoadAnswer now = answer;
    if (now == PORT_LOAD_ANYWAY || now == PORT_LOAD_BACK)
        answer = PORT_LOAD_NOT_ASKED;
    return now;
}
