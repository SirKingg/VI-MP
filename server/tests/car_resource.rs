use mlua::Lua;
use std::collections::HashMap;
use vimp_server::resources::{parse_manifest, Resource};
use vimp_server::script::{Out, Runtime};

const MODELS: &str = include_str!("../../examples/vimp-car/models.lua");
const SERVER: &str = include_str!("../../examples/vimp-car/server.lua");
const CLIENT: &str = include_str!("../../examples/vimp-car/client.lua");

#[test]
fn car_resource_registers_and_routes_through_the_server_runtime() {
    let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../examples/vimp-car");
    let manifest = parse_manifest(&std::fs::read_to_string(dir.join("fxmanifest.lua")).unwrap());
    let resource = Resource {
        name: "vimp-car".into(),
        dir,
        manifest,
    };
    let mut runtime = Runtime::new(HashMap::new());
    runtime.start(&resource).unwrap();
    runtime.player_joined(7, "player", "127.0.0.1:1", None);
    runtime.take_out();
    assert!(runtime.command("car banshee", 7));
    let output = runtime.take_out();
    assert!(output.iter().any(|out| matches!(out, Out::ClientEvent { target: 7, name, .. } if name == "vimp-car:spawn")), "{output:?}");
    assert!(runtime.stop("vimp-car"));
    assert!(!runtime.command("car banshee", 7));
}

#[test]
fn car_model_keys_match_published_vehicle_keys() {
    let lua = Lua::new();
    lua.load(MODELS).exec().unwrap();
    lua.load(
        r#"
        assert(CarModelKey('tempesta') == 0xC5DFEB180225A12A)
        assert(CarModelKey('coquette4') == 0x96F79E5E3405B7E9)
        assert(#CarModels == 20)
        "#,
    )
    .exec()
    .unwrap();
}

#[test]
fn car_command_validates_and_targets_only_the_requesting_player() {
    let lua = Lua::new();
    lua.load(
        r#"
        events = {}
        function TriggerClientEvent(...) events[#events + 1] = table.pack(...) end
        function RegisterCommand(_, fn) command = fn end
        function RegisterNetEvent(_, fn) result = fn end
        "#,
    )
    .exec()
    .unwrap();
    lua.load(MODELS).exec().unwrap();
    lua.load(SERVER).exec().unwrap();
    lua.load(
        r#"
        command(5, {'BANSHEE'})
        assert(events[1][1] == 'vimp-car:spawn' and events[1][2] == 5 and events[1][3] == 'banshee')
        command(6, {'unknown'})
        assert(events[2][1] == 'chat:addMessage' and events[2][2] == 6)
        command(6, {'banshee', 'extra'})
        assert(events[3][1] == 'chat:addMessage')
        source = 5
        result('created')
        assert(events[4][1] == 'chat:addMessage' and events[4][2] == 5)
        result('unrecognised')
        assert(#events == 4)
        "#,
    )
    .exec()
    .unwrap();
}

#[test]
fn car_client_loads_refuses_concurrency_and_reports_outcomes() {
    let lua = Lua::new();
    lua.load(
        r#"
        replies, requests = {}, 0
        loaded, creation, wait_for_creation = false, 12, false
        player_heading, expected_x, expected_y = 0, 10, 24
        function RegisterNetEvent(_, fn) spawn = fn end
        function TriggerServerEvent(_, result) replies[#replies + 1] = result end
        function HasModelLoaded(_) return loaded end
        function RequestModel(_, _) requests = requests + 1 end
        function Wait(_) coroutine.yield() end
        function PlayerPedId() return 1 end
        function GetEntityCoords(_) return {x = 10, y = 20, z = 30} end
        function GetEntityHeading(_) return player_heading end
        function CreateVehicle(model, x, y, z, heading)
            assert(model == CarModelKey('banshee'))
            assert(math.abs(x - expected_x) < 1e-9 and math.abs(y - expected_y) < 1e-9)
            assert(z == 30 and heading == player_heading)
            if wait_for_creation then coroutine.yield() end
            return creation
        end
        "#,
    )
    .exec()
    .unwrap();
    lua.load(MODELS).exec().unwrap();
    lua.load(CLIENT).exec().unwrap();
    lua.load(
        r#"
        spawn('bad')
        assert(#replies == 0)
        local pending = coroutine.create(function() spawn('banshee') end)
        assert(coroutine.resume(pending))
        assert(requests == 1 and replies[1] == 'loading')
        spawn('banshee')
        assert(replies[2] == 'busy')
        loaded = true
        assert(coroutine.resume(pending))
        assert(replies[3] == 'created')
        wait_for_creation = true
        local creating = coroutine.create(function() spawn('banshee') end)
        assert(coroutine.resume(creating))
        spawn('banshee')
        assert(replies[4] == 'busy')
        assert(coroutine.resume(creating))
        assert(replies[5] == 'created')
        wait_for_creation = false
        creation = 0
        spawn('banshee')
        assert(replies[6] == 'failed')
        loaded, requests = false, 0
        local timeout = coroutine.create(function() spawn('banshee') end)
        while coroutine.status(timeout) ~= 'dead' do
            local ok, err = coroutine.resume(timeout)
            assert(ok, err)
        end
        assert(requests == 60 and replies[#replies] == 'timeout')
        loaded, creation = true, 12
        player_heading, expected_x, expected_y = math.pi / 2, 6, 20
        spawn('banshee')
        assert(replies[#replies] == 'created')
        "#,
    )
    .exec()
    .unwrap();
}
