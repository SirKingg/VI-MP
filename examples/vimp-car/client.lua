local allowed = {}
for _, name in ipairs(CarModels) do allowed[name] = true end
local busy = false

local function reply(result)
    TriggerServerEvent('vimp-car:result', result)
end

RegisterNetEvent('vimp-car:spawn', function(name)
    if type(name) ~= 'string' or not allowed[name] then return end
    if busy then
        reply('busy')
        return
    end
    busy = true
    local model = CarModelKey(name)
    if not HasModelLoaded(model) then
        reply('loading')
        for _ = 1, 60 do
            RequestModel(model, false)
            Wait(1000)
            if HasModelLoaded(model) then break end
        end
    end
    if not HasModelLoaded(model) then
        busy = false
        reply('timeout')
        return
    end
    local ped = PlayerPedId()
    local at = GetEntityCoords(ped, false)
    local heading = GetEntityHeading(ped)
    local vehicle = CreateVehicle(model, at.x - math.sin(heading) * 4.0,
        at.y + math.cos(heading) * 4.0, at.z, heading)
    busy = false
    reply(vehicle ~= 0 and 'created' or 'failed')
end)
