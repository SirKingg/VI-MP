local dayMinutes = GetConvarInt('vimp_clock_day_minutes', 48)
if dayMinutes < 1 or dayMinutes > 1440 then
    print('vimp-clock: vimp_clock_day_minutes must be 1..1440; using 48')
    dayMinutes = 48
end
local daySeconds = dayMinutes * 60

CreateThread(function()
    while true do
        local seconds = math.floor((os.time() % daySeconds) * 86400 / daySeconds)
        TriggerClientEvent('vimp-clock:time', -1, seconds // 3600, (seconds // 60) % 60, seconds % 60)
        Wait(5000)
    end
end)
