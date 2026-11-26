#include "inventory_adapters.hpp"
#include "model.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace tracker;

namespace {
constexpr const char* underwaterRupee = "Kakariko Graveyard Underwater Boulder Rupee";

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void readBags(std::map<std::string,int>& inventory, const std::array<int,3>& items,
              const std::array<int,3>& counts) {
    std::vector<int> slots;
    bombInventory(inventory, [&](int slot) {
        require(slot >= 15 && slot <= 17, "bomb adapter read outside raw bag slots 15-17");
        slots.push_back(slot);
        return items.at(slot - 15);
    }, [&](int bag) {
        require(bag >= 0 && bag <= 2, "bomb counts must use bag indices 0-2");
        return counts.at(bag);
    });
    require(slots == std::vector<int>({15,16,17}), "adapter omitted or duplicated a bomb bag slot");
}

Json findArea(const Json& catalogue, const char* name) {
    for (const auto& area : catalogue.at("areas")) if (area.at("Name") == name) return area;
    throw std::runtime_error(std::string("Missing catalogue area: ") + name);
}

Model graveyardModel(const Json& catalogue) {
    auto fixture = catalogue;
    // Keep the real graveyard/pond rules. Barnes is present but unreachable,
    // so the solver knows refills are unavailable instead of unknown.
    fixture["areas"] = Json::array({
        Json::parse(R"({"Name":"Root","Can Transform":"Never",
            "Exits":{"Kakariko Graveyard":"Human_Link"},
            "Events":{"Can Farm Lots of Rupees":"Impossible"}})"),
        findArea(catalogue, "Kakariko Graveyard"),
        findArea(catalogue, "Kakariko Graveyard Pond"),
        findArea(catalogue, "Kakariko Barnes Bomb Shop Lower")
    });
    Model model;
    model.load(fixture);
    model.seedLoaded = true;
    model.settings = {{"Logic Rules","All Locations Reachable"},
                      {"Small Keys","Own Dungeon"},
                      {"Eldin Twilight Cleared","On"},
                      {"Starting Form","Human"}};
    for (const auto& item : catalogue.at("items")) model.inventory[item.at("Name")] = 0;
    model.inventory["Gate Keys"] = 1;
    model.inventory["Iron Boots"] = 1;
    model.inventory["Zora Armor"] = 1;
    return model;
}

void expectRupee(Model& model, Truth expected, const char* message) {
    model.solve();
    require(model.accessible.at(underwaterRupee) == expected, message);
}
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "catalogue path missing");
        std::ifstream input(argv[1]);
        Json catalogue;
        input >> catalogue;

        std::map<std::string,int> inventory;
        readBags(inventory, {0x70,0x71,0x72}, {9,6,30});
        require(inventory.at("Bomb Bag") == 3 && inventory.at("Regular Bomb Ammo") == 9 &&
                inventory.at("Water Bomb Ammo") == 6, "mixed bomb types or bag indices were confused");
        readBags(inventory, {0x71,0x71,0x70}, {3,7,4});
        require(inventory.at("Water Bomb Ammo") == 10 && inventory.at("Regular Bomb Ammo") == 4,
                "ammo in multiple bags was not aggregated");
        readBags(inventory, {0x50,0xff,0xff}, {99,99,99});
        require(inventory.at("Bomb Bag") == 1 && inventory.at("Regular Bomb Ammo") == 0 &&
                inventory.at("Water Bomb Ammo") == 0, "empty bag manufactured ammunition");
        readBags(inventory, {0xff,0xff,0xff}, {99,99,99});
        require(inventory.at("Bomb Bag") == 0 && inventory.at("Regular Bomb Ammo") == 0 &&
                inventory.at("Water Bomb Ammo") == 0, "stale counts in unowned slots granted bombs");
        readBags(inventory, {0x70,0x71,0xff}, {0,0,99});
        require(inventory.at("Bomb Bag") == 2 && inventory.at("Regular Bomb Ammo") == 0 &&
                inventory.at("Water Bomb Ammo") == 0, "zero ammo lost bag ownership or granted usable bombs");

        auto model = graveyardModel(catalogue);
        model.inventory["Bomb Bag"] = 1;
        expectRupee(model, Truth::no, "absent live-ammo observations should not grant Water Bombs");
        require(model.reached.at("Kakariko Graveyard Pond")[0] == Truth::yes &&
                model.events.at("Can Refill Water Bombs") == Truth::no,
                "regression fixture must reach the pond without a refill route");

        readBags(model.inventory, {0x70,0xff,0xff}, {20,0,0});
        expectRupee(model, Truth::no, "regular bombs incorrectly open an underwater boulder");
        require(model.evaluate("Regular_Bombs") == Truth::yes,
                "carried regular bombs were ignored without a refill route");

        // Barnes buyback changes contents, not bag count or a permanent item flag.
        readBags(model.inventory, {0x71,0xff,0xff}, {10,0,0});
        expectRupee(model, Truth::yes, "Barnes-traded Water Bombs leave the underwater rupee locked");
        require(model.inventory.at("Bomb Bag") == 1 && model.evaluate("Regular_Bombs") == Truth::no,
                "swapping to Water Bombs retained old regular-bomb stock");
        const auto details = model.checkDetails(underwaterRupee, false);
        require(details.find("Area access: OPEN") != std::string::npos &&
                details.find("Water Bomb Ammo: <span class='OPEN'>10</span>") != std::string::npos,
                "Check Details omitted carried Water Bombs or showed the pond as locked");

        // Reported randomizer save: 14 bought Water Bombs, Zora Armor, Iron
        // Boots, 16 Poes, no Gate Keys, but the physical pond barrier is gone.
        auto reported = graveyardModel(catalogue);
        reported.inventory["Gate Keys"] = 0;
        reported.inventory["Poe Soul"] = 16;
        readBags(reported.inventory, {0x71,0xff,0xff}, {14,0,0});
        expectRupee(reported, Truth::no, "owned equipment bypassed a genuinely closed pond passage");
        reported.inventory["Kakariko Graveyard Pond Open"] = graveyardPondOpen([](int save,int flag) {
            return save==3 && flag==0x66;
        });
        expectRupee(reported, Truth::yes, "actual opened pond and Barnes Water Bombs remain locked");
        require(reported.reached.at("Kakariko Graveyard Pond")[0] == Truth::yes &&
                reported.evaluate("'Can_Follow_Rutella'") == Truth::no &&
                reported.accessible.at("Rutelas Blessing") == Truth::no &&
                reported.inventory.at("Gate Keys") == 0,
                "open pond incorrectly granted Gate Keys or Rutela's reward access");
        require(reported.checkDetails(underwaterRupee,false).find("Water Bomb Ammo: <span class='OPEN'>14</span>") != std::string::npos,
                "reported Water Bomb quantity missing from Check Details");
        require(!graveyardPondOpen([](int save,int flag) { return save==3 && flag==0x65; }) &&
                !graveyardPondOpen([](int save,int flag) { return save==2 && flag==0x66; }),
                "unrelated stage or switch opened the graveyard pond");
        readBags(reported.inventory, {0x70,0xff,0xff}, {14,0,0});
        expectRupee(reported, Truth::no, "open pond passage bypassed Water Bomb requirement");

        auto armorOnly = model;
        armorOnly.inventory["Iron Boots"] = 0;
        expectRupee(armorOnly, Truth::yes, "Zora Armor alternative lost access to underwater rupee");
        auto bootsOnly = model;
        bootsOnly.inventory["Zora Armor"] = 0;
        expectRupee(bootsOnly, Truth::yes, "Iron Boots alternative lost access to underwater rupee");
        auto noEquipment = model;
        noEquipment.inventory["Iron Boots"] = noEquipment.inventory["Zora Armor"] = 0;
        expectRupee(noEquipment, Truth::no, "Water Bombs bypassed underwater equipment requirements");

        auto wolfOnly = model;
        wolfOnly.catalogue["areas"][0]["Exits"]["Kakariko Graveyard"] = "Wolf_Link";
        expectRupee(wolfOnly, Truth::no, "carried Water Bombs became usable without human form");
        require(wolfOnly.evaluate("Water_Bombs", 2) == Truth::no,
                "Water Bomb macro bypassed Human Link requirement");
        auto unreachable = model;
        unreachable.catalogue["areas"][0]["Exits"]["Kakariko Graveyard"] = "Impossible";
        expectRupee(unreachable, Truth::no, "carried Water Bombs bypassed area access");

        readBags(model.inventory, {0x71,0xff,0xff}, {0,0,0});
        expectRupee(model, Truth::no, "empty Water Bomb stock stayed usable without a refill route");
        readBags(model.inventory, {0x70,0xff,0xff}, {20,0,0});
        expectRupee(model, Truth::no, "selling Water Bombs left stale underwater access");
        require(model.inventory.at("Water Bomb Ammo") == 0 && model.evaluate("Regular_Bombs") == Truth::yes,
                "selling back to regular bombs did not refresh both ammo types");
        readBags(model.inventory, {0xff,0xff,0xff}, {10,0,0});
        expectRupee(model, Truth::no, "missing bomb bag retained usable Water Bombs");

        auto refill = graveyardModel(catalogue);
        readBags(refill.inventory, {0x50,0xff,0xff}, {0,0,0});
        refill.catalogue["areas"][0]["Events"]["Can Farm Lots of Rupees"] = "Nothing";
        refill.catalogue["areas"][0]["Exits"]["Kakariko Barnes Bomb Shop Lower"] = "Human_Link";
        expectRupee(refill, Truth::yes, "reachable Barnes refill no longer supplies an empty owned bag");
        require(refill.events.at("Can Refill Water Bombs") == Truth::yes &&
                refill.evaluate("Regular_Bombs") == Truth::yes,
                "existing regular/water refill fallback regressed");
        readBags(refill.inventory, {0xff,0xff,0xff}, {0,0,0});
        expectRupee(refill, Truth::no, "refill access granted bombs without a bag");

        readBags(model.inventory, {0x71,0xff,0xff}, {10,0,0});
        expectRupee(model, Truth::yes, "Water Bomb refill did not restore availability");
        model.resetSave();
        require(model.inventory.empty() && model.accessible.empty(), "bomb inventory leaked through save reset");
        const auto fresh = graveyardModel(catalogue);
        model.settings = fresh.settings;
        model.inventory = fresh.inventory;
        model.inventory["Bomb Bag"] = 1;
        model.seedLoaded = true;
        expectRupee(model, Truth::no, "new save inherited previous slot's Water Bomb supply");

        std::cout << "Bomb bag contents, Barnes swaps, underwater access, refill routes and save isolation passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
