// NetStunts: Stunts (1990) with online races for up to 8 players.
// Copy this file to NukemNet's "user/gamedefs" folder and restart NukemNet.
// Translates each NukemNet room into the options of NetStunts.exe:
//   Host:    NetStunts.exe -name <nickname> -room <room> -host <port> -nukemnet -command "MODE LAPS" ...
//   Others:  NetStunts.exe -name <nickname> -connect <ip>:<port>
module.exports = function () {

    const multi = ['multiplayer'];

    // Rules of the room. Only the host chooses them, and NetStunts sends them to the others. Those left
    // empty use what the host has in its own online screen.
    const rule = (order, label, description, fields) =>
        ({order, modeSupport: multi, for: 'host-only-shared', optional: true, label, description, ...fields});
    const number = (order, command, label, min, max, description) => rule(order, label, description,
        {type: 'numrange', min, max, delta: 1, value: c => ['-command', `${command} ${c.value}`]});
    const choice = (order, command, label, description, on, off) => rule(order, label, description,
        {type: 'choice', value: c => ['-command', `${command} ${c.value}`],
            choices: [{label: on, value: 'ON'}, {label: off, value: 'OFF'}]});
    // A chosen file travels as the name of the track, which the host looks for among its own
    const trackName = value => String(value || '').replace(/^.*[\\/]/, '').replace(/\.(trk|cstrk)$/i, '');
    const onlyDedicated = {dependsOn: {params: 'dedicated', show: c => !!c?.ParamEl?.dedicated}};

    const CARS = [
        ['Acura NSX', 'ANSX'], ['Audi Quattro', 'AUDI'], ['Lamborghini Countach', 'COUN'], ['Ferrari GTO', 'FGTO'],
        ['Jaguar XJR9', 'JAGU'], ['Lancia Delta', 'LANC'], ['Lamborghini LM-002', 'LM02'], ['Porsche 962', 'P962'],
        ['Porsche Carrera 4', 'PC04'], ['Porsche March Indy', 'PMIN'], ['Corvette ZR1', 'VETT'],
    ];

    const modeRules = {
        CLASSIC: {},
        TIMETRIAL: {minutes: number(20, 'TIMELIMIT', 'Minutes', 1, 9, 'Duration of each race')},
        LAPS: {laps: number(20, 'LAPS', 'Laps', 1, 9, 'Laps of each race')},
        CUP: {laps: number(20, 'LAPS', 'Laps', 1, 9, 'Laps of each of the four races')},
    };

    function makeExec(label, mode) {
        return {
            name: label,
            maxPlayers: 16, // 8 players and 8 spectators
            midGameJoin: true,
            networking: {modes: ['cs'], udpPort: {port: 27001}},
            files: {
                main: {path: 'NetStunts.exe'},
            },
            runnables: {
                // The other players start once the host's room is open
                multiplayer: {file: 'main', waitForListenPortOnProto: 'udp'},
                singleplayer: {file: 'main'},
            },
            parameters: {
                name: {order: -150, modeSupport: multi, type: 'static', for: 'private',
                    value: c => ['-name', String(c.MyName || 'Player')]},

                // Each player decides in the room's left panel
                spectate: {order: -130, modeSupport: multi, type: 'boolean', for: 'participant',
                    label: 'Only watch', description: 'Enter without a car. The host cannot choose it', value: ['-spectate']},

                host: {order: -100, modeSupport: multi, type: 'static', for: 'host-only-private',
                    value: c => ['-room', String(c.GameRoom.ChanName || 'NukemNet').replace(/^#/, ''),
                        '-host', String(c.GameRoom.MyPort),
                        '-nukemnet', '-command', `MODE ${mode}`]},

                connect: {order: -100, modeSupport: multi, type: 'static', for: 'client-only-private',
                    value: c => ['-connect', `${c.GameRoom.DestIp}:${c.GameRoom.DestPort}`]},

                // The host only runs the room: the others play, and it doesn't take up a place
                dedicated: {order: -90, modeSupport: multi, type: 'boolean', for: 'host-only-shared', label: 'Dedicated Server',
                    description: 'The host does not play', value: c => ['-dedicated', String(c.GameRoom.MyPort)]},
                video: {order: -88, modeSupport: multi, type: 'boolean', for: 'host-only-shared', label: 'Server Video',
                    description: 'Dedicated server: opens a window with an automatic camera, for streaming',
                    value: ['-video', '1'], ...onlyDedicated},
                audio: {order: -87, modeSupport: multi, type: 'boolean', for: 'host-only-shared', label: 'Server Audio',
                    description: 'Dedicated server: with sound, for streaming', value: ['-audio', '1'], ...onlyDedicated},

                ...modeRules[mode],
                maxplayers: number(20.5, 'MAXPLAYERS', 'Max Players', 2, 8, 'How many cars fit in the room, with the bots'),
                bots: number(21, 'BOTS', 'Bots', 0, 7, 'Computer cars, which leave their place to the players who enter'),
                botlevel: rule(21.5, 'Bot Level', 'How well the bots drive. The room can change it for each one', {type: 'choice',
                    value: c => ['-command', `BOTLEVEL ${c.value}`],
                    choices: [{label: 'Easy', value: 'EASY'}, {label: 'Medium', value: 'MEDIUM'}, {label: 'Hard', value: 'HARD'}]}),
                ...(mode === 'TIMETRIAL' ? {} : {
                    collisions: choice(22, 'COLLISIONS', 'Collisions', 'The cars push each other', 'On', 'Off')}),
                cars: rule(22.5, 'Cars', 'Which cars the players can choose', {type: 'choice',
                    value: c => ['-command', `CARS ${c.value}`],
                    choices: [{label: 'Any', value: 'ANY'}, {label: 'Racing cars', value: 'RACE'}, {label: 'Sports cars', value: 'SPORT'},
                        {label: 'Rally cars', value: 'RALLY'}, ...CARS.map(([label, value]) => ({label: `Only ${label}`, value}))]}),
                trackvote: choice(23, 'TRACKVOTE', 'Tracks', 'Who chooses the track of each race. A dedicated server goes on with the next one of its list',
                    'The players vote', 'The host chooses'),
                track: rule(24, 'First Track', 'The first race is on this track, without a vote. It must be in the folder of the game', {type: 'file',
                    props: {filters: [{name: 'Tracks', extensions: ['trk', 'cstrk']}]},
                    value: c => trackName(c.value) ? ['-track', trackName(c.value)] : []}),
                // Everybody in the NukemNet room receives it, so they enter without writing it
                password: {order: 25, modeSupport: multi, type: 'text', for: 'shared', optional: true, label: 'Password',
                    description: 'Only for who comes from the list of rooms or by address: the players of this NukemNet room enter without writing it',
                    value: c => c.value ? ['-password', String(c.value)] : []},
                modevote: choice(25.5, 'MODEVOTE', 'Vote for the Mode', 'The players also vote for the mode of each race', 'On', 'Off'),
                public: choice(26, 'LIST', 'Public Room', 'The room also appears in the list of rooms of NetStunts', 'On', 'Off'),
                upnp: choice(27, 'UPNP', 'Open Port (UPnP)', 'Asks the router of the host to open the port of the room', 'On', 'Off'),
                votes: choice(28, 'VOTES', 'Votes', 'The players may vote with commands in the chat, to kick somebody or change the game. !help shows them', 'On', 'Off'),
                maxspec: number(29, 'MAXSPEC', 'Max Spectators', 0, 8, 'How many people can watch at the same time'),
                maxping: {...number(30, 'MAXPING', 'Max Ping', 0, 1000, 'Slower connections must leave (0 = no limit)'), delta: 50},
            },
            tips: {html: 'Point NukemNet to the folder that has NetStunts.exe and the files of the original Stunts. The host sends the tracks and cars that others do not have.'},
        };
    }

    return {
        name: 'Stunts (NetStunts)',
        get: [],
        executables: {
            netstunts: makeExec('NetStunts - Classic race', 'CLASSIC'),
            netstuntslaps: makeExec('NetStunts - Laps', 'LAPS'),
            netstuntstrial: makeExec('NetStunts - Time trial', 'TIMETRIAL'),
            netstuntscup: makeExec('NetStunts - Cup', 'CUP'),
        },
    };
};
