RegisterNetEvent('vimp-clock:time', function(hour, minute, second)
    if type(hour) ~= 'number' or type(minute) ~= 'number' or type(second) ~= 'number'
        or hour % 1 ~= 0 or minute % 1 ~= 0 or second % 1 ~= 0
        or hour < 0 or hour > 23 or minute < 0 or minute > 59 or second < 0 or second > 59 then
        print('vimp-clock: invalid time received')
        return
    end
    SetClockTime(hour, minute, second, false)
end)
