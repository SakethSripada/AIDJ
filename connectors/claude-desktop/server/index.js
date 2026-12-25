// Starts the spritz-dj-mcp of the Spritz DJ that is installed, so that this extension never has to be updated with it.
'use strict';

const { spawn } = require('child_process');
const { existsSync } = require('fs');
const { homedir } = require('os');
const { join } = require('path');

const usualPlaces = {
    darwin: ['/Applications', join(homedir(), 'Applications')].map((folder) => join(folder, 'Spritz DJ.app/Contents/MacOS/spritz-dj-mcp')),
    win32: [join(process.env.LOCALAPPDATA || '', 'Programs'), process.env.ProgramFiles || ''].map((folder) => join(folder, 'Spritz DJ', 'spritz-dj-mcp.exe')),
    linux: ['/usr/local/bin', '/usr/bin', join(homedir(), '.local/bin')].map((folder) => join(folder, 'spritz-dj-mcp')),
};

// A setting that was left empty may arrive as its placeholder.
const chosen = process.argv[2] && !process.argv[2].startsWith('${') ? [process.argv[2]] : [];
const program = [...chosen, ...(usualPlaces[process.platform] || [])].find(existsSync);

if (!program) {
    console.error("Spritz DJ isn't installed in the usual place. Choose its spritz-dj-mcp in the settings of this extension.");
    process.exit(1);
}

// Copied and not inherited: Claude may run this script in a process of its own whose stdin isn't a real one.
const bridge = spawn(program, ['--as', 'claude-desktop'], { stdio: ['pipe', 'pipe', 'inherit'], windowsHide: true });
process.stdin.pipe(bridge.stdin);
bridge.stdout.pipe(process.stdout);

bridge.stdin.on('error', () => {}); // it has ended, which 'close' reports
bridge.on('error', (error) => { console.error(`${program}: ${error.message}`); process.exit(1); });
bridge.on('close', (code) => { process.exitCode = code || 0; process.stdin.destroy(); });
