# Repository Guidelines

## ExecPlans

编写复杂功能或进行较大重构（跨两轮及以上独立修改）时，应从设计到实现全程使用 ExecPlans（规范见 `.agent/PLANS.md`）。

## 项目结构与模块组织
`main/` 是固件主代码，按 `audio/`、`display/`、`protocols/`、`led/` 等模块拆分；`main/boards/` 存放各开发板实现与 `config.json`；`main/assets/` 存放语言与音频资源。`scripts/` 是资源生成、发版和调试脚本，`docs/` 放协议、定制开发板和代码规范文档，`partitions/` 保存分区表方案，`build/` 为本地构建产物。

## 构建、测试与开发命令
先安装 ESP-IDF 5.4+ 并导出环境。常用命令：

- `idf.py set-target esp32s3`：选择芯片目标，按板卡改为 `esp32c3`、`esp32c6`、`esp32p4` 等。
- `idf.py menuconfig`：选择 `Board Type`、语言、资源烧录方式等配置。
- `idf.py -DBOARD_NAME=mingban build`：编译当前板卡；仅改通用模块时优先先跑这个。
- `idf.py flash monitor`：烧录并查看串口日志，适合做板级冒烟验证。
- `python scripts/release.py --list-boards --json`：查看 CI/发版支持的板卡。
- `python scripts/release.py xmini-c3`：按仓库发版流程打包指定板卡。

## 编码风格与命名约定
项目使用 Google C++ 风格，并以根目录 `.clang-format` 为准。统一 4 空格缩进，建议行宽不超过 100。C++ 源文件使用 `.cc/.h`；类名用 `PascalCase`，函数与变量用 `snake_case`，宏和配置项保持全大写或 `CONFIG_*` 风格。提交前执行 `clang-format -i main\\path\\to\\file.cc`。

## 测试指南
仓库没有独立 `tests/` 目录，默认以“可编译 + 板级验证”为准。修改 `main/` 或 `main/boards/common/` 时，至少完成一次目标板 `idf.py build`；修改具体板卡时，至少编译该板并记录 `flash monitor` 结果。涉及脚本或资源生成时，补跑对应脚本并确认产物未异常。

## 提交与 Pull Request 规范
近期提交以简短祈使句为主，如 `fix(esp32c5): ...`、`Fix/echoear memory leak`、`Bump to 2.2.4`。建议格式为 `type(scope): summary`，一次提交只做一类变更。PR 需要写清影响范围、目标板卡/芯片、复现与验证步骤；涉及界面、串口日志或烧录问题时附截图或关键日志；若改动配置，请说明是否需要更新 `sdkconfig`、分区表或资源文件。

## 配置与资源注意事项
不要提交私有服务器地址、密钥或设备专有信息。新增板卡时，优先参考 `docs/custom-board.md`，在 `main/boards/<board>/` 下增量实现，不要直接覆盖现有板型。分区表 `v1` 与 `v2` 不兼容，涉及 OTA 或闪存布局的变更必须在 PR 中单独说明。
