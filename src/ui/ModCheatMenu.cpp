/*-------------------------------------------------------------------------------

    BARONY
    File: ModCheatMenu.cpp
    Desc: contains code for the Mod Cheat Menu UI

    Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
    See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "ModCheatMenu.hpp"
#include "Font.hpp"
#include "Image.hpp"
#include "../main.hpp"
#include "../draw.hpp"
#include "../input.hpp"
#include "../player.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../collision.hpp" 
#include "../magic/magic.hpp"
#include "../net.hpp"
#include "../interface/interface.hpp"
#include <cstdlib>
#include "../mod_tools.hpp"

extern TTF_Font* ttf12;
extern TTF_Font* ttf16;
extern bool loadnextlevel;
extern bool loadingSameLevelAsCurrent;
extern bool betterGodMode;
extern bool infMana;
extern bool bypassCost;
extern bool noclip;
extern bool buddhamode;
extern bool disableHunger;
extern int skipLevelsOnLoad;
static const char* smallfont_outline = "fonts/pixel_maz_multiline.ttf#16#2";
static const char* smallfont_outline_desc = "fonts/pixel_maz_multiline.ttf#12#1";

// Global instance
ModCheatMenu modCheatMenu;

ModCheatMenu::ModCheatMenu() = default;

// ---------------------------------------------------------------------------
// "Give Spell" prompt
//
// This used to be routed through MainMenu::workshopEditPrompt(), which
// creates its frame as a child of main_menu_frame. That frame does not
// exist while the player is in-game (which is exactly when the mod cheat
// menu is open), so createPrompt() silently returned nullptr and clicking
// "Give Spell" did nothing. It also called setWidgetBack("cancel") to try
// to close the prompt, but setWidgetBack() only sets a controller/keyboard
// navigation target - it never closes or destroys anything.
//
// The fix builds a small self-contained prompt as a child of the cheat
// menu's own mainFrame, and closes it properly via closeActivePrompt().
// ---------------------------------------------------------------------------
namespace ModCheatCommands {

    void toggleInvisibility() {
        int player = clientnum;
        Stat* stats;
        Entity* entity = players[clientnum]->entity;
        stats = entity->getStats();

        if ( !entity->isInvisible() )
        {
            for ( node_t* node = map.creatures->first; node != nullptr; node = node->next )
            {
                Entity* creature = (Entity*)node->element;
                if ( creature && creature->behavior == &actMonster && creature->monsterTarget == entity->getUID() )
                {
                    if ( !creature->isBossMonster() )
                    {
                        //Abort if invalid creature (boss, shopkeep, etc).
                        real_t dist = entityDist(entity, creature);
                        if ( dist > STRIKERANGE * 3 )
                        {
                            // lose track of invis target.
                            creature->monsterReleaseAttackTarget();
                        }
                    }
                }
            }
                entity->setEffect(EFF_INVISIBLE, true, -1, true);
        }
        else {
            entity->setEffect(EFF_INVISIBLE, false, 0, true);
        }

        serverUpdateEffects(player);
    }
    void levelUp() {
        int player = clientnum;
        if (multiplayer == CLIENT)
            {
                // request level up
                strcpy((char*)net_packet->data, "CLVL");
                net_packet->data[4] = clientnum;
                net_packet->address.host = net_server.host;
                net_packet->address.port = net_server.port;
                net_packet->len = 5;
                sendPacketSafe(net_sock, -1, net_packet, 0);

        }

        else if (players[clientnum] && players[clientnum]->entity)
            {
                players[clientnum]->entity->getStats()->EXP += 100;
                
            }
    }
    void loadNextFloor(int floorsToSkip) {
        if (multiplayer == CLIENT)
            {
                strcpy((char*)net_packet->data, "NXTF");
                net_packet->data[4] = floorsToSkip;
                net_packet->address.host = net_server.host;
                net_packet->address.port = net_server.port;
                net_packet->len = 5;
                sendPacketSafe(net_sock, -1, net_packet, 0);
        }

        else {
            if (floorsToSkip == -1) {
                loadingSameLevelAsCurrent = true;
            }
            skipLevelsOnLoad = floorsToSkip;
            loadnextlevel = true; 
        }
    }
    void toggleGodMode() {

        if (multiplayer == CLIENT)
            {
                strcpy((char*)net_packet->data, "GODM");
                net_packet->address.host = net_server.host;
                net_packet->address.port = net_server.port;
                net_packet->len = 4;
                sendPacketSafe(net_sock, -1, net_packet, 0);

        }

        else {
                betterGodMode = !betterGodMode; 
        }
    }
    void toggleInfMana() {

        if (multiplayer == CLIENT)
            {
                strcpy((char*)net_packet->data, "INFM");
                net_packet->address.host = net_server.host;
                net_packet->address.port = net_server.port;
                net_packet->len = 4;
                sendPacketSafe(net_sock, -1, net_packet, 0);

        }

        else {
                infMana = !infMana; 
        }
    }
    void toggleNoClip() {
        noclip = !noclip;
    }
    void toggleDontDie() {
        buddhamode = !buddhamode;
    }
    void toggleDisableHunger() {
        disableHunger = !disableHunger;
    }
    void toggleSaveDeletion() {
        allowSaveDeletion = !allowSaveDeletion;
    }
    void toggleShardOfVitality() {
        shardOfVitality = !shardOfVitality;
    }
    void enchantWeapon() {
        GenericGUI[clientnum].openEnchantWeaponGUIBypass();
    }
    void giveGold(int goldAmount) {

        stats[clientnum]->GOLD += goldAmount;
    }
    void learnSpell(int spellID) {
        if (multiplayer == CLIENT) {
            // request level up
            strcpy((char*)net_packet->data, "ASPL");
            net_packet->data[4] = clientnum;
            net_packet->data[5] = spellID;
            net_packet->address.host = net_server.host;
            net_packet->address.port = net_server.port;
            net_packet->len = 6;
            sendPacketSafe(net_sock, -1, net_packet, 0);
        }
        else if (players[clientnum] && players[clientnum]->entity) {
            addSpell(spellID, clientnum, true);
        }
    }
    void learnAllSpells() {
        for (int i = 0; i < NUM_SPELLS; ++i)
        {
            learnSpell(i);
        }
    }
    void revealMap() {
        mapLevel2(clientnum);
    }
    void tryRevive() {
        if ( !players[clientnum] )
        {
            return;
        }

        if ( players[clientnum]->entity )
        {
            // alive: just top up HP
            if ( multiplayer == CLIENT )
            {
                strcpy((char*)net_packet->data, "RVIV");
                net_packet->data[4] = clientnum;
                net_packet->address.host = net_server.host;
                net_packet->address.port = net_server.port;
                net_packet->len = 5;
                sendPacketSafe(net_sock, -1, net_packet, 0);
            }
            else
            {
                stats[clientnum]->HP = stats[clientnum]->MAXHP;
            }
            return;
        }

        // dead: use the normal respawn path.
        // client -> sends REZZ and the server builds the body; host -> creates it directly.
        players[clientnum]->ghost.respawn();
    }
    void badRevive() {
        int num = clientnum;
        int spawnX = players[clientnum]->entity->x;
        int spawnY = players[clientnum]->entity->y;
        players[num]->ghost.setActive(false);
		list_RemoveNode(players[num]->ghost.my->mynode);
		players[num]->ghost.my = nullptr;
        Entity* entity = newEntity(113, 1, map.entities, nullptr);
        entity->x = spawnX * 16.0 + 8;
        entity->y = spawnY * 16.0 + 8;
        entity->z = -1;
        entity->sizex = 1;
        entity->sizey = 1;
        entity->flags[INVISIBLE] = false;
        entity->flags[GENIUS] = true;
        entity->behavior = &actPlayer;
        entity->skill[2] = num;
		entity->focalx = limbs[HUMAN][0][0]; // 0
		entity->focaly = limbs[HUMAN][0][1]; // 0
		entity->focalz = limbs[HUMAN][0][2]; // -1.5
		entity->sizex = 4;
		entity->sizey = 4;
		entity->yaw = 0.0;
		entity->addToCreatureList(map.creatures);
        if ( multiplayer == CLIENT )
		{
			entity->flags[UPDATENEEDED] = false;
		}
		else
		{
			entity->flags[UPDATENEEDED] = true;
		}
        entity->flags[BLOCKSIGHT] = true;
		players[num]->entity = entity;
		stats[num]->HP = stats[num]->MAXHP / 2;
    }
    // The server is authoritative for stats, but remote clients only learn about
    // attributes and proficiencies through the ATTR / SKIL packets (which are only
    // sent on level up etc). HP/MP/hunger get re-sent periodically, which is why
    // vitals already "just worked". Push the edited values to the owning client.
    static void syncStatEditToClient(int cn, int category, int index) {
        if ( multiplayer != SERVER || cn <= 0 || cn >= MAXPLAYERS )
            return;
        if ( client_disconnected[cn] || players[cn]->isLocalPlayer() || !stats[cn] )
            return;
        Stat* s = stats[cn];
        if ( category == 0 ) {
            strcpy((char*)net_packet->data, "ATTR");
            net_packet->data[4] = clientnum;
            net_packet->data[5] = (Uint8)(Sint8)std::max(-128, std::min(127, (int)s->STR));
            net_packet->data[6] = (Uint8)(Sint8)std::max(-128, std::min(127, (int)s->DEX));
            net_packet->data[7] = (Uint8)(Sint8)std::max(-128, std::min(127, (int)s->CON));
            net_packet->data[8] = (Uint8)(Sint8)std::max(-128, std::min(127, (int)s->INT));
            net_packet->data[9] = (Uint8)(Sint8)std::max(-128, std::min(127, (int)s->PER));
            net_packet->data[10] = (Uint8)(Sint8)std::max(-128, std::min(127, (int)s->CHR));
            net_packet->data[11] = (Uint8)s->EXP;
            net_packet->data[12] = (Uint8)s->LVL;
            SDLNet_Write16((Sint16)s->HP, &net_packet->data[13]);
            SDLNet_Write16((Sint16)s->MAXHP, &net_packet->data[15]);
            SDLNet_Write16((Sint16)s->MP, &net_packet->data[17]);
            SDLNet_Write16((Sint16)s->MAXMP, &net_packet->data[19]);
            net_packet->address.host = net_clients[cn - 1].host;
            net_packet->address.port = net_clients[cn - 1].port;
            net_packet->len = 21;
            sendPacketSafe(net_sock, -1, net_packet, cn - 1);
        }
        else if ( category == 1 ) {
            strcpy((char*)net_packet->data, "SKIL");
            net_packet->data[4] = clientnum;
            net_packet->data[5] = index;
            // low 7 bits = value (0-100), high bit = "show level up animation" (off)
            net_packet->data[6] = (Uint8)(std::max(0, std::min(100, (int)s->getProficiency(index))) & 0x7F);
            net_packet->address.host = net_clients[cn - 1].host;
            net_packet->address.port = net_clients[cn - 1].port;
            net_packet->len = 7;
            sendPacketSafe(net_sock, -1, net_packet, cn - 1);
        }
    }
    void applyStatEdit(int cn, int category, int index, Sint16 value) {
        if (!stats[cn])
            return;
        switch ( category ) {
            case 0: // attributes
                switch ( index ) {
                    case 0: stats[cn]->STR = value; break;
                    case 1: stats[cn]->DEX = value; break;
                    case 2: stats[cn]->CON = value; break;
                    case 3: stats[cn]->INT = value; break;
                    case 4: stats[cn]->PER = value; break;
                    case 5: stats[cn]->CHR = value; break;
                    default: return;
                }
                break;
            case 1: // proficiencies
                if ( index < 0 || index >= (int)getProNames().size() )
                    return;
                stats[cn]->setProficiency(index, value);
                break;
            case 2: // vitals
                switch ( index ) {
                    case 0: stats[cn]->MAXHP = value; break;
                    case 1: stats[cn]->HP = value; break;
                    case 2: stats[cn]->MAXMP = value; break;
                    case 3: stats[cn]->MP = value; break;
                    case 4: stats[cn]->HUNGER = value; break;
                    default: return;
                }
                break;
            default:
                return;
        }
        syncStatEditToClient(cn, category, index);
    }
    void editStat(int category, int index, Sint16 value) {
        int player = clientnum;
        if ( multiplayer == CLIENT ) {
            // request stat edit from the server
            strcpy((char*)net_packet->data, "CATT");
            net_packet->data[4] = clientnum;
            net_packet->data[5] = category;
            net_packet->data[6] = index;
            SDLNet_Write16(value, &net_packet->data[7]);
            net_packet->address.host = net_server.host;
            net_packet->address.port = net_server.port;
            net_packet->len = 9;
            sendPacketSafe(net_sock, -1, net_packet, 0);
        }
        else if ( players[clientnum] && players[clientnum]->entity ) {
            // host / single player: apply directly, like levelUp()
            applyStatEdit(player, category, index, value);
        }
    }

    std::vector<std::string> getMonsterNames() {
        std::vector<std::string> monsterNames = {
            "human",
            "rat",
            "goblin",
            "slime",
            "troll",
            "bat",
            "spider",
            "ghoul",
            "skeleton",
            "scorpion",
            "imp",
            "crab",
            "gnome",
            "demon",
            "succubus",
            "mimic",
            "lich",
            "minotaur",
            "devil",
            "shopkeeper",
            "kobold",
            "scarab",
            "crystalgolem",
            "incubus",
            "vampire",
            "shadow",
            "cockatrice",
            "insectoid",
            "goatman",
            "automaton",
            "lichice",
            "lichfire",
            "sentrybot",
            "spellbot",
            "gyrobot",
            "dummybot",
            "bugbear",
            "dryad",
            "myconid",
            "salamander",
            "gremlin",
            "revenant_skull",
            "minimimic",
            "monster_adorcised_weapon",
            "flame_elemental",
            "hologram",
            "moth",
            "earth_elemental",
            "duck_small"
        };
        return monsterNames;
    }
    
    std::vector<std::string> getAttNames() {
        std::vector<std::string> attNames = {
            "Strength",
            "Dexterity",
            "Constitution",
            "Intelligence",
            "Perception",
            "Charisma"
        };
        return attNames;
    }
    std::vector<Monster> getMonsterIDS() {
        std::vector<Monster> monsterIDS = {
            HUMAN,
            RAT,
            GOBLIN,
            SLIME,
            TROLL,
            BAT_SMALL,
            SPIDER,
            GHOUL,
            SKELETON,
            SCORPION,
            CREATURE_IMP,
            CRAB,
            GNOME,
            DEMON,
            SUCCUBUS,
            MIMIC,
            LICH,
            MINOTAUR,
            DEVIL,
            SHOPKEEPER,
            KOBOLD,
            SCARAB,
            CRYSTALGOLEM,
            INCUBUS,
            VAMPIRE,
            SHADOW,
            COCKATRICE,
            INSECTOID,
            GOATMAN,
            AUTOMATON,
            LICH_ICE,
            LICH_FIRE,
            SENTRYBOT,
            SPELLBOT,
            GYROBOT,
            DUMMYBOT,
            BUGBEAR,
            DRYAD,
            MYCONID,
            SALAMANDER,
            GREMLIN,
            REVENANT_SKULL,
            MINIMIMIC,
            MONSTER_ADORCISED_WEAPON,
            FLAME_ELEMENTAL,
            HOLOGRAM,
            MOTH_SMALL,
            EARTH_ELEMENTAL,
            DUCK_SMALL
        };

        return monsterIDS;
    }
    std::vector<std::string> getProNames() {
        std::vector<std::string> proNames = {
            "Lockpicking",   // PRO_LOCKPICKING  0
            "Stealth",       // PRO_STEALTH      1
            "Trading",       // PRO_TRADING      2
            "Appraisal",     // PRO_APPRAISAL    3
            "Thaumaturgy",   // PRO_THAUMATURGY  4
            "Leadership",    // PRO_LEADERSHIP   5
            "Mysticism",     // PRO_MYSTICISM    6
            "Sorcery",       // PRO_SORCERY      7
            "Ranged",        // PRO_RANGED       8
            "Sword",         // PRO_SWORD        9
            "Mace",          // PRO_MACE         10
            "Axe",           // PRO_AXE          11
            "Polearm",       // PRO_POLEARM      12
            "Shield",        // PRO_SHIELD       13
            "Unarmed",       // PRO_UNARMED      14
            "Alchemy"        // PRO_ALCHEMY      15
        };
        return proNames;
    }
}






static void onGiveSpellPromptOkay(Button& button)
    {
        Widget* parent = button.getParent();
        if ( !parent )
        {
            return;
        }

        Frame* promptFrame = static_cast<Frame*>(parent);
        Field* field = promptFrame->findField("field");

        int player = clientnum;
        if ( field && field->getText()[0] != '\0' )
        {
            int spellID = std::atoi(field->getText());
            if ( spellID >= 0 )
            {
                addSpell(spellID, player, true);
            }
        }

        modCheatMenu.closeActivePrompt();
    }
    
static void tryLaunchImGUI() {
    if (players[clientnum]->isLocalPlayerAlive()) {
		if ( ImGui_t::isInit )
		{
			ImGui_t::queueDeinit = true;
		}
		else
		{
			ImGui_t::queueInit = true;
		}
    }

    // toggleModCheatMenu();
}
static void onGiveSpellPromptCancel(Button& button)
{
    modCheatMenu.closeActivePrompt();
}

void ModCheatMenu::promptGiveSpell()
{
    if ( !mainFrame || activePrompt )
    {
        // Menu isn't open, or a prompt is already up - never stack two.
        return;
    }

    Frame* dimmer = mainFrame->addFrame("give_spell_dimmer");
    dimmer->setSize(SDL_Rect{ 0, 0, menuRect.w, menuRect.h });
    dimmer->setActualSize(dimmer->getSize());
    dimmer->setColor(makeColor(0, 0, 0, 160));
    dimmer->setBorder(0);

    const SDL_Rect promptRect{ (menuRect.w - 360) / 2, (menuRect.h - 160) / 2, 360, 160 };

    Frame* prompt = dimmer->addFrame("give_spell_prompt");
    prompt->setSize(promptRect);
    prompt->setActualSize(SDL_Rect{ 0, 0, promptRect.w, promptRect.h });
    prompt->setColor(makeColor(35, 30, 25, 255));
    prompt->setBorder(2);

    Field* text = prompt->addField("text", 256);
    text->setSize(SDL_Rect{ 16, 12, promptRect.w - 32, 40 });
    text->setFont(smallfont_outline_desc);
    text->setText("Enter the numeric ID of the spell you want to grant:");
    text->setHJustify(Field::justify_t::CENTER);
    text->setVJustify(Field::justify_t::TOP);
    text->setEditable(false);
    text->setColor(makeColor(255, 255, 255, 255));

    Field* field = prompt->addField("field", 16);
    field->setSize(SDL_Rect{ 16, 58, promptRect.w - 32, 28 });
    field->setFont(smallfont_outline);
    field->setText("");
    field->setEditable(true);
    field->setScroll(true);
    field->setHJustify(Field::justify_t::LEFT);
    field->setVJustify(Field::justify_t::CENTER);
    field->setColor(makeColor(166, 123, 81, 255));
    field->setWidgetSearchParent(prompt->getName());
    field->setWidgetDown("okay");
    field->setWidgetBack("cancel");
    field->select();

    const int buttonW = (promptRect.w - 32 - 8) / 2;
    const int buttonY = promptRect.h - 44;

    Button* okay = prompt->addButton("okay");
    okay->setSize(SDL_Rect{ 16, buttonY, buttonW, 32 });
    okay->setText("Grant");
    okay->setFont(smallfont_outline);
    okay->setBackground("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_GoBack00.png");
    okay->setBackgroundHighlighted("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_GoBackHigh00.png");
    okay->setBackgroundActivated("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_GoBackPress00.png");
    okay->setColor(makeColor(255, 255, 255, 255));
    okay->setHighlightColor(makeColor(255, 255, 255, 255));
    okay->setWidgetSearchParent(prompt->getName());
    okay->setWidgetUp("field");
    okay->setWidgetRight("cancel");
    okay->setWidgetBack("cancel");
    okay->setCallback(onGiveSpellPromptOkay);

    Button* cancel = prompt->addButton("cancel");
    cancel->setSize(SDL_Rect{ 16 + buttonW + 8, buttonY, buttonW, 32 });
    cancel->setText("Cancel");
    cancel->setFont(smallfont_outline);
    cancel->setBackground("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_Abandon00.png");
    cancel->setBackgroundHighlighted("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_AbandonHigh00.png");
    cancel->setBackgroundActivated("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_AbandonPress00.png");
    cancel->setColor(makeColor(255, 255, 255, 255));
    cancel->setHighlightColor(makeColor(255, 255, 255, 255));
    cancel->setWidgetSearchParent(prompt->getName());
    cancel->setWidgetLeft("okay");
    cancel->setWidgetUp("field");
    cancel->setWidgetBack("cancel");
    cancel->setCallback(onGiveSpellPromptCancel);

    activePrompt = dimmer;
}

void ModCheatMenu::closeActivePrompt()
{
    if ( activePrompt )
    {
        activePrompt->removeSelf();
        activePrompt = nullptr;
    }
}


void initModCheatMenu()
{
    modCheatMenu.init();

    // "Give spell" opens a self-contained prompt to enter a Spell ID to grant.
//     modCheatMenu.addButton(
//         "Give Spell",
//         "Opens prompt to enter a Spell ID to grant the player",
//         []() { modCheatMenu.promptGiveSpell(); }
//     );
    // modCheatMenu.addButton(
	// 	"Next level",
	// 	"Enters next level",
	// 	[]() { ModCheatCommands::loadNextFloor(); }
	// );
    // modCheatMenu.addButton(
	// 	"Try Revive",
	// 	"sets player HP to 1",
    //     []() { stats[clientnum]->HP = stats[clientnum]->MAXHP; }
	// );
//     modCheatMenu.addButton("God mode",
// 		"Toggles god mode",
//         []() { toggleGodMode(); }
// 	);
//     modCheatMenu.addButton(
// 		"Level up",
// 		"Eliminate all monsters",
// 		[]() { levelUp(); }

// );
//     modCheatMenu.addButton("Learn all spells", "Learns all spells", []() {
//         for (int i = 0; i < NUM_SPELLS; ++i)
//         {
//             addSpell(i, clientnum, true);
//         }
//         });
//     modCheatMenu.addButton("Reveal Map", "Show entire map", []() {mapLevel2(0);});
//     modCheatMenu.addButton("Inf mana", "use god mode", []() {toggleInfMana(); });
//     modCheatMenu.addButton("Invisibility", "Toggle invisibility", []() { toggleInvisibility(); });
//     modCheatMenu.addButton("Enchant weapon", "Opens the Enchant weapon UI", []() { enchantWeapon(); });
//     modCheatMenu.addButton("Give gold", "Gives you 500 gold", []() { giveGold(); });
    // modCheatMenu.addButton("Open ImGUI", "Trys to open ImGUI", []() { tryLaunchImGUI(); });

}

void updateModCheatMenuExample()
{
    if ( modCheatMenu.isOpen() )
    {
        modCheatMenu.handleInput();
        modCheatMenu.update();
    }
}

void drawModCheatMenuExample()
{
    if ( modCheatMenu.isOpen() )
    {
        modCheatMenu.draw();
    }
}

void toggleModCheatMenu()
{

    tryLaunchImGUI();

}

ModCheatMenu::~ModCheatMenu()
{
    deinit();
}

void ModCheatMenu::init()
{

    menuRect = SDL_Rect{ 800, 100, 600, 800 };

    mainFrame = new Frame("mod_cheat_menu");
    if ( mainFrame )
    {
		mainFrame->setSize(SDL_Rect{ 200, 0, menuRect.w, menuRect.h });
		mainFrame->setActualSize(SDL_Rect{0, 0, mainFrame->getSize().w, mainFrame->getSize().h});
        mainFrame->setDisabled(false);
    }

    titleText = Text::get("MOD CHEAT MENU", "fonts/pixel_normal.ttf16", textColor, 0);
}

void ModCheatMenu::deinit()
{
    closeActivePrompt();
    destroyUIElements();

    if ( mainFrame )
    {
        delete mainFrame;
        mainFrame = nullptr;
    }

    titleText = nullptr;
    menuItems.clear();
}

void ModCheatMenu::open()
{
    if ( !bMenuOpen )
    {
        bMenuOpen = true;
        createUIElements();
        updateItemDisplay();
        selectedItemIndex = 0;
        scrollOffset = 0;

        if ( !itemButtons.empty() )
        {
            itemButtons[0]->select();
        }
    }
}

void ModCheatMenu::close()
{
    if ( bMenuOpen )
    {
        bMenuOpen = false;
        closeActivePrompt();
        destroyUIElements();
    }
}

void ModCheatMenu::update()
{
    if ( !bMenuOpen || menuItems.empty() )
    {
        return;
    }

    updateItemDisplay();
}

void ModCheatMenu::draw()
{
    if ( !bMenuOpen )
    {
        return;
    }

    // 1. DRAW BACKGROUND & BORDER
    // Dark semi-transparent background frame
    Uint32 bgColorSemiTransparent = makeColor(20, 20, 20, 230);
    drawBox(&menuRect, bgColorSemiTransparent, 230);

    // Gold/Yellow menu border frame
    Uint32 borderColor = makeColor(166, 123, 81, 255);
    drawRect(&menuRect, borderColor, 2);

    // Header title
    if ( ttf16 )
    {
        ttfPrintTextFormatted(ttf16, menuRect.x + 20, menuRect.y + 15, "MOD CHEAT MENU");
    }

    // 2. DRAW FRAME WIDGETS (buttons + descriptions + any open prompt)
    //
    // Descriptions used to be drawn separately below via raw ttf calls
    // computed from menuRect, using a different x-offset (menuRect.x + 25)
    // than the buttons (which sit at local x = 20 inside mainFrame). That
    // meant the two could drift out of alignment, and the loop wouldn't
    // move if the frame ever scrolled. Descriptions are now real Field
    // widgets created alongside their buttons in createUIElements(), using
    // the exact same local coordinate space, so mainFrame->draw() renders
    // both buttons and descriptions in lockstep, always aligned.
    if ( mainFrame )
    {
        mainFrame->draw();
    }
}

void ModCheatMenu::handleInput()
{
    if ( !bMenuOpen || menuItems.empty() )
    {
        return;
    }

    if ( mainFrame )
    {
        mainFrame->process();
    }

    Input& input = Input::inputs[0];

    if ( activePrompt )
    {
        // A modal prompt is open - let its own widgets (handled above via
        // mainFrame->process()) take input, and only allow cancel through
        // to close it. Don't let arrow keys change the list selection
        // behind the modal.
        if ( input.consumeBinaryToggle("MenuCancel") )
        {
            closeActivePrompt();
        }
        return;
    }

    if ( input.consumeBinaryToggle("MenuUp") )
    {
        selectedItemIndex = (selectedItemIndex - 1 + menuItems.size()) % menuItems.size();
        if ( selectedItemIndex >= 0 && selectedItemIndex < (int)itemButtons.size() )
        {
            itemButtons[selectedItemIndex]->select();
        }
    }
    if ( input.consumeBinaryToggle("MenuDown") )
    {
        selectedItemIndex = (selectedItemIndex + 1) % menuItems.size();
        if ( selectedItemIndex >= 0 && selectedItemIndex < (int)itemButtons.size() )
        {
            itemButtons[selectedItemIndex]->select();
        }
    }
    if ( input.consumeBinaryToggle("MenuLeft") )
    {
        handleItemSelection(selectedItemIndex);
    }
    if ( input.consumeBinaryToggle("MenuCancel") )
    {
        close();
    }
}

void ModCheatMenu::addButton(const std::string& name, const std::string& description, std::function<void()> callback)
{
    MenuItem item;
    item.name = name;
    item.description = description;
    item.callback = callback;
    item.type = MenuItem::BUTTON;
    menuItems.push_back(item);
}

void ModCheatMenu::addCheckbox(const std::string& name, const std::string& description, bool* statePtr)
{
    MenuItem item;
    item.name = name;
    item.description = description;
    item.type = MenuItem::CHECKBOX;
    item.checkboxState = statePtr;
    menuItems.push_back(item);
}

void ModCheatMenu::addTextField(const std::string& name, const std::string& description, std::string* valuePtr)
{
    MenuItem item;
    item.name = name;
    item.description = description;
    item.type = MenuItem::TEXT_FIELD;
    item.textFieldValue = valuePtr;
    menuItems.push_back(item);
}

static void ModCheatMenu_onButtonClicked(Button& button)
{
    static const std::string prefix = "mod_cheat_btn_";
    const std::string& name = button.getName();
    if ( name.size() > prefix.size() && name.compare(0, prefix.size(), prefix) == 0 )
    {
        int index = std::atoi(name.c_str() + prefix.size());
        modCheatMenu.handleItemSelection(index);
    }
}

void ModCheatMenu::createUIElements()
{
    destroyUIElements();

    if ( !mainFrame )
    {
        return;
    }

    const int itemWidth = menuRect.w - (kItemMarginX * 2);

    for ( size_t i = 0; i < menuItems.size(); ++i )
    {
        // Buttons and their descriptions are placed relative to the same
        // per-item slot (kListStartY + i * kItemHeight), in the same local
        // coordinate space of mainFrame, so they can never fall out of
        // alignment with each other.
        const int slotY = kListStartY + (int)(i * kItemHeight);

        Button* btn = mainFrame->addButton(("mod_cheat_btn_" + std::to_string(i)).c_str());
        if ( btn )
        {
            btn->setText(menuItems[i].name.c_str());
            btn->setBackground("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_GoBack00.png");
            btn->setBackgroundHighlighted("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_GoBackHigh00.png");
            btn->setBackgroundActivated("*images/ui/Main Menus/Disconnect/UI_Disconnect_Button_GoBackPress00.png");

            btn->setSize(SDL_Rect{ kItemMarginX, slotY, itemWidth, kButtonHeight });

            btn->setColor(makeColor(255, 255, 255, 255));
            btn->setHighlightColor(selectedColor);
            btn->setFont(smallfont_outline);

            btn->setCallback(ModCheatMenu_onButtonClicked);

            itemButtons.push_back(btn);
        }

        if ( !menuItems[i].description.empty() )
        {
            Field* desc = mainFrame->addField(("mod_cheat_desc_" + std::to_string(i)).c_str(), 256);
            if ( desc )
            {
                // Sits directly beneath its button, sharing the button's x
                // and width so the left edges always line up.
                const int descY = slotY + kButtonHeight + 2;
                const int descHeight = kItemHeight - kButtonHeight - 2;
                desc->setSize(SDL_Rect{ kItemMarginX + 5, descY, itemWidth - 5, descHeight });
                desc->setFont(smallfont_outline_desc);
                desc->setText(menuItems[i].description.c_str());
                desc->setHJustify(Field::justify_t::LEFT);
                desc->setVJustify(Field::justify_t::TOP);
                desc->setEditable(false);
                desc->setColor(makeColor(180, 180, 180, 255));

                itemDescriptions.push_back(desc);
            }
        }
    }
}

void ModCheatMenu::destroyUIElements()
{
    // The old version only cleared these vectors, never actually removing
    // the underlying widgets from mainFrame. Since createUIElements() adds
    // buttons/fields by the same names every time ("mod_cheat_btn_0", ...),
    // re-opening the menu without this step would either accumulate
    // duplicate widgets or hit a name collision, depending on the Frame
    // implementation. removeSelf() is the same mechanism the rest of the
    // codebase uses to tear down widgets/frames, so use it here too.
    for ( Button* btn : itemButtons )
    {
        if ( btn )
        {
            btn->removeSelf();
        }
    }
    for ( Field* desc : itemDescriptions )
    {
        if ( desc )
        {
            desc->removeSelf();
        }
    }

    itemButtons.clear();
    itemDescriptions.clear();
}

void ModCheatMenu::updateItemDisplay()
{
    // Update displayed items based on scroll offset
}

void ModCheatMenu::handleItemSelection(int itemIndex)
{
    if ( itemIndex < 0 || itemIndex >= (int)menuItems.size() )
    {
        return;
    }

    selectedItemIndex = itemIndex;
    MenuItem& item = menuItems[itemIndex];

    switch ( item.type )
    {
        case MenuItem::BUTTON:
            if ( item.callback )
            {
                item.callback();
            }
            break;

        case MenuItem::CHECKBOX:
            if ( item.checkboxState )
            {
                *item.checkboxState = !(*item.checkboxState);
            }
            break;

        case MenuItem::TEXT_FIELD:
            break;
    }
}