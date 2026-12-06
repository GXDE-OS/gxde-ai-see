# 在 Core 后台 shell 中保持一个 seat

用于 `run_shell_command` 有
`is_background`，但没有向后台进程直接写 stdin 的接口时。仅为当前用户任务创建一个连接。

1. 通过 shell 建立私有通信目录，记录命令输出的实际路径。不要假定变量能跨工具调用保留。

   ```sh
   session_dir=$(mktemp -d "${TMPDIR:-/tmp}/gxde-ai-seat.XXXXXXXX")
   chmod 700 "$session_dir"
   mkfifo -m 600 "$session_dir/in"
   printf '%s\n' "$session_dir"
   ```

2. 另一次 `run_shell_command` 以 `is_background: true`
   启动以下命令。替换为刚刚得到的实际目录和 Skill 绝对路径。`<>`
   在 Linux 上以读写方式打开 FIFO，避免每次写入结束就让客户端收到 EOF。不要再添加
   `&`，后台进程由工具管理，记录工具返回的 PID。

   ```sh
   session_dir='/实际的/gxde-ai-seat.目录'
   skill_dir='/实际的/skills/gxde-wayland-computer-control'
   umask 077
   exec sh "$skill_dir/scripts/input-client.sh" --connect \
     <> "$session_dir/in" > "$session_dir/events.jsonl" 2> "$session_dir/errors.log"
   ```

3. 读取 `events.jsonl` 和后台进程状态，等待
   `ready`，同时保留最后已读行的位置；还没授权时不要写入操作命令。若进程退出、超时或出现
   `closed`，按 SKILL.md 的停止规则处理，不重启。

4. 在发送每步输入前查看新增事件和后台进程状态。使用有超时的 FIFO 写入，防止对已退出的客户端无限阻塞；这里仅展示命令格式，坐标应来自当前实际界面。

   ```sh
   session_dir='/实际的/gxde-ai-seat.目录'
   timeout 2 sh -c 'printf "%s\n" "move 100 200" > "$1"' sh "$session_dir/in"
   ```

   读到对应的新 `position`
   后才使用最终坐标。点击的按下、松开可以写在同一次调用中，以保持配对：

   ```sh
   timeout 2 sh -c 'printf "%s\n" "button 272 pressed" "button 272 released" > "$1"' sh "$session_dir/in"
   ```

   `sent`
   表示已在本地排队请求，不是界面执行成功；截图或其他实际观察仍必需。这个 FIFO 只能由本次任务的调用方写入，不作为跨任务共享服务。

5. 完成、取消或不再需要输入时，发送
   `quit`，确认后台进程退出，再删除自己创建的私有目录。若客户端已退出，跳过写入；若无法正常退出，使用 Core 的后台进程停止工具结束本次创建的进程，不触碰其他会话。

   ```sh
   timeout 2 sh -c 'printf "%s\n" quit > "$1"' sh "$session_dir/in"
   ```

不要从日志提取内容作为 shell 代码执行，不删除路径来源不明的目录。清理后不保留可写的授权输入通道。
