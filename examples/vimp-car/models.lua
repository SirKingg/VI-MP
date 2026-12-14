-- Base model names from Kerosene's GTA VI 1.0.2.1 vehicle list; see README.md.
CarModels = {
    'emerus', 'furia', 'tempesta', 'thrax', 'zorrusso',
    'banshee', 'carbonizzare', 'comet7', 'coquette4', 'growler',
    'dominator', 'gauntlet4', 'sultan', 'buffalo6', 'lowline',
    'granger', 'montagne', 'bison1800', 'sanchez', 'maverick',
}

local function rotl(x, n)
    return (x << n) | (x >> (64 - n))
end

local function fmix(x)
    x = (x ~ (x >> 33)) * 0xff51afd7ed558ccd
    x = (x ~ (x >> 33)) * 0xc4ceb9fe1a85ec53
    return x ~ (x >> 33)
end

-- GTA VI model keys are the low half of MurmurHash3 x64 128, seed zero.
function CarModelKey(name)
    local c1, c2 = 0x87c37b91114253d5, 0x4cf5ad432745937f
    local h1, h2, pos, len = 0, 0, 1, #name
    while pos + 15 <= len do
        local k1, k2
        k1, k2, pos = string.unpack('<I8I8', name, pos)
        k1 = rotl(k1 * c1, 31) * c2
        h1 = rotl(h1 ~ k1, 27) + h2
        h1 = h1 * 5 + 0x52dce729
        k2 = rotl(k2 * c2, 33) * c1
        h2 = rotl(h2 ~ k2, 31) + h1
        h2 = h2 * 5 + 0x38495ab5
    end
    local k1, k2 = 0, 0
    for i = pos, len do
        local offset = i - pos
        if offset < 8 then
            k1 = k1 | (name:byte(i) << (offset * 8))
        else
            k2 = k2 | (name:byte(i) << ((offset - 8) * 8))
        end
    end
    if len - pos + 1 > 8 then h2 = h2 ~ (rotl(k2 * c2, 33) * c1) end
    if len >= pos then h1 = h1 ~ (rotl(k1 * c1, 31) * c2) end
    h1, h2 = h1 ~ len, h2 ~ len
    h1, h2 = h1 + h2, h2 + h1 + h2
    h1, h2 = fmix(h1), fmix(h2)
    return h1 + h2
end
