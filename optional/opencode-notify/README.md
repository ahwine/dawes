# OpenCode Notification Plugin (`opencode-notify`)

Sends branded desktop turn-completion notifications for **OpenCode** (`v2.6+`) through `~/.local/bin/agent-turn-notify` with the OpenCode ASCII SVG logo, concise task title, reply summary, and click-to-focus window tracking.

## Installation

1. Copy this plugin into your OpenCode plugins directory:
   ```bash
   mkdir -p ~/.config/opencode/plugins/opencode-notify
   cp -a package.json src ~/.config/opencode/plugins/opencode-notify/
   ```
2. Disable OpenCode's generic built-in terminal notification in `~/.config/opencode/cli.json` to avoid duplicate alerts:
   ```json
   "attention": {
     "notifications": false
   }
   ```
3. Reload OpenCode configuration:
   ```bash
   opencode reload
   opencode plugin list
   ```
