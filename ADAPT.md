# 对 jinsb 的改造说明

本仓库是 [`34306/jinsb`](https://github.com/34306/jinsb) 的 fork（上游提交 `8d26fba`）。
改造目标是让它能承载更多从 roothide 插件移植过来的 tweak。

## 改了什么

### 1. 脚本引擎新增本地能力（`jinsb/Script.m`）

原来的 JS 运行时只能操作 SpringBoard 的对象，脚本无法访问本地文件、网络、持久化存储。
现在在 `make_tweak()` 中额外暴露了以下 API（脚本内直接可用）：

| API | 说明 |
|---|---|
| `local("NSFileManager")` | 拿到 jinsb 进程内的本地类/对象（`NSFileManager`、`NSURLSession`、`NSUserDefaults`、`NSNotificationCenter` 等），返回一个可用的代理，可以直接调用它的方法 |
| `readFile(path)` | 读文本文件，失败返回 `null` |
| `writeFile(path, data)` | 原子写文本文件，返回 `true/false` |
| `appendFile(path, data)` | 追加写，返回 `true/false` |
| `fileExists(path)` / `fileRemove(path)` / `fileList(path)` | 文件存在、删除、列目录 |
| `httpGet(url, cb)` / `httpPost(url, body, cb)` / `httpRequest(method, url, body, cb)` | 异步 HTTP 请求；`body` 传对象时自动按 JSON 发送；回调参数 `{status, body?, error?}` |
| `storeGet(key)` / `storeSet(key, value)` | 基于 `NSUserDefaults` 的持久化键值（键名带 `js.` 前缀），支持字符串/数字/数组/字典 |
| `clipboardGet()` / `clipboardSet(text)` | 读写系统剪贴板 |

回调（`httpGet` 等）在 `rl_tweak_queue()` 上执行，与 `after`/`every` 的线程模型一致，可安全调用 `cls()`/`hook()` 之外的脚本逻辑。

> 注意：文件与网络操作发生在 **jinsb 自己这个 App 的进程** 里，受 iOS 沙盒限制。
> 能访问的是 jinsb 的容器、`Documents` 等可读路径；`/var/mobile/...` 下别的 App 沙盒路径仍然读不到。
> 网络请求受 ATS 限制，`http://` 明文地址可能被系统拦截，优先用 `https://`。

### 2. `package.json` 的 `app` 字段支持多值与通配（5 个文件）

以前一个包只能绑定一个 bundle id；现在 `app` 可以是：

```json
"app": ["com.a.app", "com.b.app"]      // 多个 App
"app": "*"                              // 任意被注入的 App
```

涉及修改：

- `jinsb/Script.m`：`for_this_target()` 支持数组/通配匹配（`app_field_has_target` / `app_field_matches`）
- `jinsb/AppInject.m`：`app_tweaks()`、`tweak_script_set_active()`、`tweak_script_is_running()` 改为按包匹配多个引擎
- `jinsb/Sources.m`：内置源安装（`ready_made`）时识别数组/通配
- `jinsb/AppsUI.m`：Apps 页为数组里每个具体 bundle 生成条目（`*` 不单独列条目）
- `jinsb/PrefsUI.m`：判断“是否 App 插件”时识别数组/通配，避免出现在 SpringBoard 的 Tweaks 页

### 3. 没有改动的部分

- 内核利用与注入链（`Inject.m`/`Pump.m`/`Kernel.m`）、hook 引擎（`Hook.m`）、桥接层（`Bridge.m`）保持不变。
- 内置 Theos tweak 的编译流程（`tools/add_tweak.sh`）保持不变。

## 仍然做不到的（改代码也绕不过去的硬限制）

这些是 jinsb 的架构限制，与脚本 API 多少无关：

1. **不能直接运行 Cydia/Sileo 的 `.deb`/dylib 插件**。`Hook.m` 的 `MSHookFunction` 是空实现：
   SpringBoard 的代码页受 TXM 保护无法打补丁，第三方 dylib 也不能映射进 SpringBoard/目标 App。
   jinsb 的做法是“脚本/编译进 App 的代码运行在 jinsb 进程内，通过异常泵转发调用”。
2. **不能 hook C 函数**（`getifaddrs`、`sysctl`、`uname`、`CTLineCreateWithAttributedString` 等），
   依赖这些的插件（TTHD VPN Bypass、钉钉平板伪装的 `sysctl`/`MobileGestalt`、MeloNX 中文化）依然无法移植。
3. **没有守护进程 / LaunchDaemon / CCSupport 控制中心模块 / PreferenceBundle**。
   相关插件（CCAll、NetworkModeCC、ShortcutDock、HotspotVPN DNS、s2fix、TunnelMCP）依然无法移植。
4. **每个 App 进程需要手动 Inject，一次运行最多 3 个 App**（`AppInject.m` 的 `ENGINE(1..3)`），
   App 关闭后注入失效。全局型插件（如 hdmifix）只能逐个 App 注入，不能自动覆盖所有进程。
5. **只有二进制、没有源码的插件**（`com.mz.*`、AntiBlackout、DMDIFix 等）无法还原行为。

## 如何使用这些新能力

例：把之前没法移植的“写日志文件”类插件改成 jinsb 脚本：

```js
const path = "/var/mobile/Documents/wbnet.log";   // 仅示例路径，实际请使用 jinsb 可写目录
if (!fileExists(path)) writeFile(path, "");
appendFile(path, "[log] hook installed\n");
```

例：为多个 App 同时生效的包（替代原来的 NoSplashAd 多 App 分发）：

```json
{
  "id": "com.mingzi.jinsb.nosplash",
  "name": "开屏去广告 (多 App)",
  "version": "1.0",
  "app": ["com.gdmobile.gmcchh", "com.BlackBee.Xlife", "ctrip.com"]
}
```

## 构建

本仓库代码本身不含构建产物，改完后需要在 macOS 上用 Xcode 编译验证：

```sh
TEAM=<team id> BID=<bundle id> ./build.sh
```

本次修改只动了 `jinsb/` 下的 `.m` 源码，没有改 `project.pbxproj`（工程使用文件系统同步组，加文件无需改工程）。
由于无法在沙箱中运行 Xcode，这些改动**尚未经过编译与真机验证**。
