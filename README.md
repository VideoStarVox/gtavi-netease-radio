<p align="center">
  <img src="./assets/banner.png" alt="NetEase Radio for GTA VI" width="100%" />
</p>

<p align="center">
  <strong>简体中文</strong> · <a href="./README.en.md">English</a>
</p>

---

开车逛街想听自己的网易云歌单，又不想为了听歌后台挂着桌面客户端，也不想装一整套 Kerosene，于是干脆自己撸了个独立版的车载电台。

最早的想法来自 [spotify-radio-kerosene](https://github.com/Yannam-Builds/spotify-radio-kerosene)，不过这边基本推倒重写了一遍：彻底脱离 Kerosene，只依赖一个轻量的 `ViceHook.dll`，直接调网易云接口并用 Windows 自带的 Media Foundation（`MFPlay`）播歌。登录靠本地网页扫码（`127.0.0.1:16380`），扫一次就会把 Cookie 存在本地，下次进游戏自动续上，不用反复扫。

## 平时怎么用

- **网页扫码登录 + 记住 Cookie**：内置一个只监听本机回环地址（`127.0.0.1:16380`）的暗色网页控制台，二维码完全本地离线生成。手机网易云扫一扫就能登录，Cookie 自动存在本地；如果偶尔扫码抽风，页面里也留了手动粘贴 Cookie 的入口。
- **常用歌单基本都有**：支持每日推荐、私人 FM（快播完自动续拉）、你自己创建和收藏的歌单（包括「我喜欢的音乐」）、热歌榜 / 新歌榜 / 飙升榜，也支持直接搜歌点播。
- **跟车内电台自动联动**：上车后把游戏原版电台切到**关闭**，网易云就会自动开始放；切回游戏电台或者下车就自动暂停。如果下车也想继续听，在菜单里把「下车自动暂停」关掉就行。
- **游戏内中文菜单 + 悬浮卡片**：按 `F5`（或者手柄 `RB + 十字键左`）可以呼出内置中文菜单，切换歌单、调电台音量、换音质（128k / 320k / FLAC）、调整悬浮卡片位置和缩放、一键打开浏览器控制台都在里面。切歌或上车时屏幕角落会弹出带专辑封面的半透明卡片。
- **轻量、不折腾**：不需要 Kerosene，也不需要在电脑上装或打开网易云客户端；和 MenyooDX12、天气修复补丁以及插帧工具一起用目前没遇到冲突。

## 安装方法

1. 确认你的 `Larp\mods\` 目录下已经有 `ViceHook.dll`（本插件只依赖它，**不需要** Kerosene）。
2. 前往本仓库的 [Releases](../../releases) 页面下载最新的压缩包（如 `NetEaseRadio-v0.1.0-Windows-x64.zip`）。
3. 把压缩包里的内容直接解压到 `Larp\` 根目录，放好后的结构大概长这样：

```text
Larp\
├── 网易云电台网页控制台.cmd
└── mods\
    ├── ViceHook.dll
    ├── NetEaseRadio.asi
    └── NetEaseRadio\
        └── NetEaseRadioWeb.exe
```

> 提醒一下：Larp 自己会加载 `mods\` 里的插件，不需要也不建议往根目录再放旧版 `dxgi.dll` 或 `xinput1_4.dll`。

## 第一次扫码登录

游戏外和游戏内两种方式都可以，读的是同一份本地配置和 Cookie：

- **开游戏前登录（推荐）**：直接双击 `Larp\网易云电台网页控制台.cmd`，会自动弹出 `http://127.0.0.1:16380`。用手机网易云 App 扫一扫确认登录，顺手点首歌试听一下确认有声，然后直接关掉窗口进游戏就行。
- **在游戏里登录**：进游戏后按 `F5` 呼出菜单，选第一项「在浏览器打开扫码/控制台」，同样会跳出登录页。

登录信息只保存在 `Larp\mods\NetEaseRadio\cookie.txt`，纯本地存放，不会上传到任何第三方服务器。想换号直接在网页里点「退出登录」，或者手动删掉 `cookie.txt` 即可。

## 快捷键与手柄操作

| 操作 | 键盘 | 手柄（默认） |
| --- | --- | --- |
| 打开 / 关闭游戏内电台菜单 | `F5` | `RB + 十字键左` |
| 菜单内上下移动 / 调选项 | 方向键 或 小键盘 `8/2/4/6` | 十字键 |
| 菜单内确认 / 返回 | `Enter` / `Backspace`（或小键盘 `5/0`） | `A` / `B` |
| 全局播放 / 暂停 | `Alt + P` | 车内按住 `右摇杆(R3) + 十字键上` |
| 全局下一首 / 上一首 | `Alt + →` / `Alt + ←` | 车内按住 `右摇杆(R3) + 十字键右 / 左` |

手柄方案可以在 `F5` 菜单里切，除了默认的「右摇杆按下 + 十字键」，也提供「`A` 播放暂停 / `X` 下一首」和「关闭」。

## 几个提前说明的事

- **VIP 与无版权灰歌**：完全按你登录的网易云账号本身权限走，不做任何解锁或绕过。如果歌单里混进没版权或者需要会员但当前账号播不了的歌，会自动跳过换下一首（单次最多连续跳过 5 首）。
- **开着代理也能正常放**：拉接口和下音频文件时默认优先直连，连不上再自动回退到系统代理，所以挂着海外梯子玩游戏一般也不会抽风。
- **缓存都在游戏目录里**：封面和临时音频文件统一放在 `Larp\mods\NetEaseRadio\cache\`，音频只用两个槽位轮换覆盖，不会越攒越大，也不会往 `C:` 盘乱写东西。
- **端口冲突处理**：网页控制台默认开在 `16380`，如果正好被别的程序占了会自动顺延尝试到 `16389`。

## 从源码自己编译

Windows 下用 `llvm-mingw`（UCRT x86_64）就能直接编，不用装庞大的 Visual Studio。把 `llvm-mingw\bin` 放进 `PATH`，或者直接用 `-MingwRoot` 指定路径：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_mingw.ps1 -MingwRoot "D:\tools\llvm-mingw-ucrt-x86_64"
```

编好的 `NetEaseRadio.asi` 和 `NetEaseRadioWeb.exe` 会落在 `dist\` 目录里，已经静态链接了 C++ 运行时，直接拷进游戏目录就能跑，不缺 DLL。

## 致谢与许可

- 最初的思路和卡片灵感来自 Pranav 的 [spotify-radio-kerosene](https://github.com/Yannam-Builds/spotify-radio-kerosene)（MIT）。
- 依赖或内嵌的开源组件：[ViceHook SDK](https://github.com/ACDevkit/Kerosene)（MIT，原生表为 CC BY 4.0）、[Project Nayuki QR-Code-generator](https://github.com/nayuki/QR-Code-generator)（MIT）、[nlohmann/json](https://github.com/nlohmann/json)（MIT）。详细声明见 [THIRD_PARTY_NOTICES.md](./THIRD_PARTY_NOTICES.md)。
- 本仓库代码基于 [MIT License](./LICENSE) 开源。GTA VI 与网易云音乐相关商标均归各自版权方所有，本项目纯属个人自制 Mod，与 Rockstar Games、Take-Two 及网易均无关联。
