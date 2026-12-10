# 集成的第三方库信息
## ZCode
- **上游**: https://github.com/zai-org/ZCode.git
- **许可**: [Apache License Version 2.0](./ZCode/LICENSE)
- **声明**: [NOTICE.md](./ZCode/NOTICE.md), [THIRD-PARTY-NOTICES.md](./ZCode/THIRD-PARTY-NOTICES.md), [third-party/README.md](./ZCode/third-party/README.md)
- **提交ID**: `82a618d43999f50b22115cfba5d602ec2c6b9e8b`
- **提交日期**: Mon Dec 7 19:13:48 2026 +0800
- **检出日期**: Thu Dec 10 14:55:57 2026 -0600

### 开源合规说明
- `ZCode` 第一方源码采用 **Apache-2.0** 许可，与本项目的 `GPL-3.0-or-later` 许可兼容；上游 `LICENSE`、`NOTICE.md`、`THIRD-PARTY-NOTICES.md` 及 `third-party/` 声明材料已完整保留。
- 集成时仅移除了 `.git` 元数据，未修改 `ZCode` 内任何文件；后续如修改 `./ZCode/` 内文件，须按 Apache-2.0 第 4(b) 条在对应文件中注明修改声明。
- `./ZCode/public/logo/` 等商标及品牌标识受 Apache-2.0 第 6 条约束，不作为本项目品牌资产使用。
- 若后续将 `./ZCode/` 纳入构建、安装包或 Debian 源码包分发，需先行处理 `./ZCode/apps/zcode-cli/dependencies/native-search/` 下的预编译二进制归档，以及 `./ZCode/third-party/README.md` 中列出的 `reviewRequired` 待核验事项。
