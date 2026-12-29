// SPDX-License-Identifier: MPL-2.0
const fs = require("node:fs"), path = require("node:path"), assert = require("node:assert/strict");
const data = fs.readFileSync(path.join(process.env.FB_GAME, "CommunityResources/Docs/zh-Hans.json"));
const groups = JSON.parse(data.toString(data[0] === 255 ? "utf16le" : "utf8").replace(/^\uFEFF/,""));
const byId = new Map(groups.flatMap(g=>g.Classes.map(x=>[x.ClassName,x])));
const checks = [];
for (const [name, expected] of [
    ["Recipe_IronPlate_C",[-30,20]],
    ["Recipe_IronPlateReinforced_C",[-30,-60,5]],
    ["Recipe_Plastic_C",[-30,20,10]],
    ["Recipe_Alternate_IngotIron_C",[-40,-10,75]]
]) {
    const r = byId.get(name);
    let i=0;
    for (const [isOutput,field] of [[false,r.mIngredients],[true,r.mProduct]]) {
        for(const m of field.matchAll(/\.([A-Za-z0-9_]+_C)'",Amount=(\d+)/g)) {
            const d = byId.get(m[1]);
            const fluid = ["RF_GAS","RF_LIQUID"].includes(d.mForm);
            const input = isOutput ? 0 : +m[2], output = isOutput ? +m[2] : 0;
            const reference = expected[i++];
            assert(Number.isFinite(reference) && reference>0 === isOutput);
            checks.push("check(recipe("+output+","+input+",cycles("+Number(r.mManufactoringDuration)+",false),1).scaled(unit("+fluid+")),"+Math.max(0,reference)+","+Math.max(0,-reference)+");");
        }
    }
    assert.equal(i,expected.length);
}
for(const [gen,fuel,rate] of [["Build_GeneratorCoal_C","Desc_Coal_C",15],["Build_GeneratorFuel_C","Desc_LiquidFuel_C",20]]) {
    const d=byId.get(fuel);
    checks.push("assert(fuelPerMinute("+Number(byId.get(gen).mPowerProduction)+","+Number(d.mEnergyValue)+")*unit("+(d.mForm==="RF_LIQUID")+")=="+rate+");");
}
fs.writeFileSync(path.join(__dirname,"GameData.inl"),checks.join("\n")+"\n");
console.log("Built "+checks.length+" numeric assertions from local game data");
