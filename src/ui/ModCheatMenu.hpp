/*-------------------------------------------------------------------------------

	BARONY
	File: ModCheatMenu.hpp
	Desc: contains declarations for the Mod Cheat Menu UI

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#pragma once

#include "Frame.hpp"
#include "Button.hpp"
#include "Field.hpp"
#include "Text.hpp"
#include "Image.hpp"
#include <vector>
#include <functional>
#include "../monster.hpp"
namespace ModCheatCommands {

    void toggleInvisibility();
    void levelUp();
    void loadNextFloor(int floorsToSkip);
    void toggleGodMode();
    void toggleInfMana();
	void toggleNoClip();
    void toggleDontDie();
	void toggleSaveDeletion();
	void toggleShardOfVitality();
	void toggleDisableHunger();
	void enchantWeapon();
    void giveGold(int goldAmount);
	void learnSpell(int spellID);
	void learnAllSpells();
	void revealMap();
	void tryRevive();
	void badRevive();
	void applyStatEdit(int cn, int category, int index, Sint16 value);
	void editStat(int category, int index, Sint16 value);
	std::vector<std::string> getMonsterNames();
	std::vector<std::string> getAttNames();
	std::vector<Monster> getMonsterIDS();
	std::vector<std::string> getProNames();

}
class ModCheatMenu
{
public:
	ModCheatMenu();
	~ModCheatMenu();
	void toggleInvisibility();
	// Initialization and cleanup
	void init();
	void deinit();

	// UI management
	void open();
	void close();
	bool isOpen() const { return bMenuOpen; }

	// Rendering and updates
	void update();
	void draw();
	void handleInput();

	// Menu item management
	struct MenuItem
	{
		std::string name;
		std::string description;
		std::function<void()> callback;
		enum Type { BUTTON, CHECKBOX, TEXT_FIELD } type;
		bool* checkboxState = nullptr;
		std::string* textFieldValue = nullptr;
	};

	void addButton(const std::string& name, const std::string& description, std::function<void()> callback);
	void addCheckbox(const std::string& name, const std::string& description, bool* statePtr);
	void addTextField(const std::string& name, const std::string& description, std::string* valuePtr);
	void handleItemSelection(int itemIndex);

	// Self-contained modal text-entry prompt (does not depend on MainMenu's
	// main_menu_frame, so it works correctly while in-game).
	void promptGiveSpell();
	void closeActivePrompt();
	bool isPromptOpen() const { return activePrompt != nullptr; }

private:
	bool bMenuOpen = false;
	int scrollOffset = 0;
	int selectedItemIndex = 0;
	std::vector<MenuItem> menuItems;

	// UI Elements
	Frame* mainFrame = nullptr;
	Text* titleText = nullptr;
	std::vector<Button*> itemButtons;
	std::vector<Field*> itemDescriptions;

	// The currently open modal prompt (e.g. "Give Spell"), if any.
	// This is a child frame of mainFrame, so it is destroyed automatically
	// whenever mainFrame is destroyed, but we also track/close it explicitly
	// so it never gets left open behind a closed menu.
	Frame* activePrompt = nullptr;

	// Styling
	SDL_Rect menuRect;
	Uint32 bgColor = 0x000000FF;
	Uint32 textColor = 0xFFFFFFFF;
	Uint32 selectedColor = 0xFFFF00FF;
	Uint32 descriptionColor = 0xAAAAAAAA;

	// Layout constants shared between button and description placement,
	// so the two can never drift out of alignment with each other.
	static const int kListStartY = 50;
	static const int kItemHeight = 50;
	static const int kButtonHeight = 26;
	static const int kItemMarginX = 20;

	// Helper functions
	void createUIElements();
	void destroyUIElements();
	void updateItemDisplay();
};

// Global instance
extern ModCheatMenu modCheatMenu;

// Example helper functions for integration
void initModCheatMenu();
void updateModCheatMenuExample();
void drawModCheatMenuExample();
void toggleModCheatMenu();