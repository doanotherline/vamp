<div align="center">

<img width="250" height="250" alt="vamp" src="assets/logo.png" />

# vamp
runtime dumper

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![Visual Studio 2022](https://img.shields.io/badge/Visual_Studio-2022-5C2D91?style=for-the-badge&logo=visualstudio&logoColor=white)
![Source 1 + 2](https://img.shields.io/badge/engine-source_1_%2B_2-F05A28?style=for-the-badge)
![x64 x86](https://img.shields.io/badge/arch-x64_%2B_x86-444?style=for-the-badge)

</div>

## confirmed games

| game | inject | reads | last dump |
|---|---|---|---|
| cs2 | `gen.dll` | schema system | 2026-11-24 |
| deadlock | `gen.dll` | schema system | 2026-12-02 |
| tf2 | `gen.dll` | netvars | 2026-12-03, 387 tables, 1724 fields |
| l4d2 | `gen32.dll` | netvars | 2026-12-03, 299 tables, 1628 fields |
| tf2 32-bit (`tf.exe`) | `gen32.dll` | netvars | offline only |

other source games work too. engine comes from the loaded modules, namespace from the exe name.

## build

vs 2022 with **Desktop development with C++**. open `vamp.sln`, pick `Ship`, build `x64` and `x86`.

```
bin\Ship\gen.dll //64-bit, source 1 + source 2
bin\Ship\gen32.dll // 32-bit, source 1 only
```

`Dev` is the unoptimised build with debug info.

## run

inject any time after the game window is up, ll or mm. the dump is @ `C:\vamp\<game>\`,
replacing the last dump of that game and nothing else.

```
[ vamp ] source engine schema to header-only sdk, built Dec  3 2026 08:28:32
[ vamp ] tf_win64.exe -> source 1, namespace tf2
[ netvars ] VClient017 at 0x7FFB97A29008, class list from vtable slot 8
[ schema ] 1 scopes, 387 classes, 0 enums, 1724 fields
[ emit ] found an earlier dump in C:\vamp\tf2 -> removed 8 files and folders
[ emit ] add C:\vamp\tf2 to your include path and include tf2.hh
```

| env | default | what |
|---|---|---|
| `VAMP_OUT` | `C:\vamp` | parent folder |
| `VAMP_NAMESPACE` | exe name | namespace, folder, header |
| `VAMP_WAIT` | `120` | seconds before giving up |
| `VAMP_SETTLE` | `4` | stable polls before a source 2 dump |
| `VAMP_KEEP` | off | `1` skips the wipe |
| `VAMP_EXTRAS` | none | your own headers, copied into `<namespace>/extras/` |

## sdk

```
tf2.hh // include this
tf2/runtime.hh // accessors, engine types, live lookup
tf2/classes.hh // every class, bases first
tf2/offsets.hh // plain constexpr offsets, no windows.h
tf2/enums.hh // enums at their real width
tf2/metadata.hh // schema annotations, opt-in
diagnostic.txt // what the dumper found and how
```

```cpp
#include <tf2.hh>

void tick(void* entity) {
    auto* player = tf2::cast<tf2::CTFPlayer>(entity);
    if (player->m_iHealth() <= 0) return;
    for (const tf2::CBaseHandle& wearable : player->m_hMyWearables()) use(wearable.entry());
}
```

first accessor calls `tf2::attach()`, which reads every offset from the running game. after that a patch that
only moves fields needs no re-dump, and a field the game dropped keeps its dumped value.

| field | accessor |
|---|---|
| builtin | `std::int32_t& m_iHealth()` |
| class / enum | `MoveType_t& m_MoveType()` |
| array | `array_ref<float, 3> m_Colors()` |
| bitfield | `bit_ref<bool, 1> m_bIsAlive()` |
| engine type | `CUtlVector<T>&` `CHandle<T>&` `CBaseHandle&` `Vector&` `QAngle&` |
| unknown | `opaque<N>&`, `N` measured from the gap to the next field |
| static (source 2) | `resolve(statics::Class::field)` |

`attach(ptr)` takes the interface if you have it, `is_attached()` and `size_of<T>()` are there too.
types the engine never describes (`CUserCmd`) go in `VAMP_EXTRAS`.

## updating

everything a game patch can break is in [`src/update.hxx`](src/update.hxx). the dumper and the generated sdk both
read from it.

| what | used for |
|---|---|
| `source2::type_scope_signatures` | scope list offset in `CSchemaSystem` |
| `source2::declared_table_signatures` | class and enum table offsets in a scope |
| `source2::type_scopes` `declared_classes` `declared_enums` | fallback when sigs and probes both miss |
| `source2::*_window_*` | how far the probes search |
| `source2::interfaces` `source1::interfaces` | interface versions tried, in order |
| `source2::module_name` `source1::module_name` | where the type info lives |

the log says per offset whether it came from a `sig`, a probe (`probed`) or the fallback (`baked`). if it says `baked` after a
patch, fix the sig.

## how

**source 2**

| offset | sig | probe |
|---|---|---|
| scope list | `type_scope_signatures` | vector slots in the window, entries must be scopes with real bindings |
| class / enum tables | `declared_table_signatures` | `add` / `lea` immediates in each scopes vfuncs, scored as hash tables |
| static fields | none | 256 bindings sampled, every count / array / stride combo scored |

**source 1**

| step | how |
|---|---|
| class list | `GetAllClasses` found by its code (`mov rax,[rip+x]; ret` / `mov eax,[x]; ret`), not its slot |
| tables | `ClientClass` table named after the class, `baseclass` becomes the c++ base |
| offset 0 tables | merged into their class |
| `000` tables, `DPT_Array` | fixed arrays |
| `RecvPropUtlVector` | `CUtlVector<T>` at the offset in its extra data |
| int width | last store before `ret` in the receive proxy |
| bool | 1 byte named `m_b` / `m_is` / `m_has` + capital |

## errors

| log | fix |
|---|---|
| `no client class list after 120s -> <step>` | the step is what broke, check `update.hxx` |
| `timed out while the schema was still growing` | raise `VAMP_WAIT` |
| `no schema after Ns` | `schemasystem.dll` never loaded |
| `runs no engine this build knows` | wrong dll, 32-bit games need `gen32.dll` |
| classes missing | injected during a map change, inject again |
| old behaviour | check the build time on the first line |

## layout

```
src/update.hxx // everything that changes between game builds
src/core/ // module walk, guarded reads, pattern scan, instruction decode, log
src/model/ // engine-neutral dump
src/source2/ // schema system backend
src/source1/ // netvar backend
src/gen/ // headers from a model::snapshot, never sees an engine type
src/main/ // dll entry, game table, settings
```

new engine = new folder under `src/` that fills a `model::snapshot`, a row in `main/games.hh`, a `case` in
`main/backends.cc`. `source1` is the example.

## limits

- source 1 only has networked fields, struct sizes are lower bounds
- flags with no prefix (`m_firing`) stay `std::int8_t`
- an int proxy vamp cant read is treated as 4 bytes, `diagnostic.txt` lists them
- cs2 and deadlock register no static fields right now, so no `statics` namespace

<div align="center">
<sub>not affiliated with valve :)</sub>
</div>
