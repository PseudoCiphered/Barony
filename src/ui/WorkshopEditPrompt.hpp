#pragma once

class Frame;
class Button;

namespace MainMenu
{
    Frame* workshopEditPrompt(
        const char* window_text,
        const char* tip_text,
        const char* okay_text,
        const char* cancel_text,
        void (*okay_callback)(Button&),
        void (*cancel_callback)(Button&),
        bool leftRed = true,
        bool rightRed = false
    );
}