say("Hello, traveler. This conversation is running on the local server.")
if not askYesNo("Would you like a small field kit?") then
    say("Perhaps another time.")
    return
end

local choice = askMenu("Choose a supply.", {"Training token", "Travel fund"})
if choice == 1 then
    giveItem(2000000, 1)
elseif choice == 2 then
    gainMeso(100)
end
assert(hasItem(2000000, choice == 1 and 1 or 0))
gainExp(25)
gainMeso(10)
warp("Map/Map0/000020000.img")
spawnMob(100100)
setQuestState(1000, getQuestState(1000) + 1)
say("Safe travels.")
