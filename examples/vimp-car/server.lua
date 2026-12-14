local allowed = {}
for _, name in ipairs(CarModels) do allowed[name] = true end

local function say(player, text)
    TriggerClientEvent('chat:addMessage', player, { args = { 'car', text } })
end

RegisterCommand('car', function(player, args)
    if player == 0 then
        print('car: this command must be used by a player')
        return
    end
    local name = (args[1] or ''):lower()
    if name == '' or name == 'list' then
        say(player, 'Usage: /car <model>. Models: ' .. table.concat(CarModels, ', ', 1, 10))
        say(player, table.concat(CarModels, ', ', 11))
    elseif #args ~= 1 or not allowed[name] then
        say(player, 'Unknown model. Use /car list.')
    else
        TriggerClientEvent('vimp-car:spawn', player, name)
    end
end, false)

local replies = {
    busy = 'A vehicle request is already in progress.',
    loading = 'Loading model; please wait.',
    timeout = 'Model did not load within 60 seconds.',
    failed = 'The game could not create that vehicle.',
    created = 'Vehicle created nearby.',
}
RegisterNetEvent('vimp-car:result', function(result)
    if replies[result] then say(source, replies[result]) end
end)
