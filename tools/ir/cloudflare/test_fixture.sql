INSERT OR IGNORE INTO ir_charts(chart_hash,notes) VALUES ('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',10);
INSERT OR IGNORE INTO ir_charts(chart_hash,notes,combo_limit) VALUES ('cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc',10,15);
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash)
VALUES ('hcn_fixture','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at)
SELECT 'df0790f236013511e91fa4532fb7761f62320a51a3868dabf4a13fe5f53e3263',id,4102444800 FROM ir_users WHERE alias='hcn_fixture';
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash)
VALUES ('expired_fixture','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at)
SELECT 'add5b41fc5a881fc87ef4640581ed5ff7fe5eab39640b3a3e6e8b90f0aa71730',id,1 FROM ir_users WHERE alias='expired_fixture';

-- Automatic registration: an operator-registered chart and six signed-in players (tokens are the digits 1 to 6, each repeated 64 times).
INSERT OR IGNORE INTO ir_charts(chart_hash,notes) VALUES ('c0b3ad1c574307c4c594383b6a03af1035841333a01b64ee8d2367b9b5d203d0',10);
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash) VALUES ('reg_fixture_1','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at) SELECT '3138bb9bc78df27c473ecfd1410f7bd45ebac1f59cf3ff9cfe4db77aab7aedd3',id,4102444800 FROM ir_users WHERE alias='reg_fixture_1';
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash) VALUES ('reg_fixture_2','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at) SELECT '4f2e8d65483c641648cdb374ae9d8abd368d269e4ddffe092a8237b8162cddd6',id,4102444800 FROM ir_users WHERE alias='reg_fixture_2';
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash) VALUES ('reg_fixture_3','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at) SELECT '79bd7d7fd684b399857c582b1b7172ddf277d4fe1b027ec52b28da3ae381e675',id,4102444800 FROM ir_users WHERE alias='reg_fixture_3';
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash) VALUES ('reg_fixture_4','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at) SELECT 'f435f2420b50c70ec80865cf8e20b169874165fb8576b48633caf2a8176d2e4a',id,4102444800 FROM ir_users WHERE alias='reg_fixture_4';
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash) VALUES ('reg_fixture_5','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at) SELECT '911878b1ff94a6daecaba1d7ef6fda0b97116a16291389427b402a013a2ae79f',id,4102444800 FROM ir_users WHERE alias='reg_fixture_5';
INSERT OR IGNORE INTO ir_users(alias,salt,password_hash) VALUES ('reg_fixture_6','00000000000000000000000000000000','0000000000000000000000000000000000000000000000000000000000000000');
INSERT OR IGNORE INTO ir_sessions(token_hash,user_id,expires_at) SELECT 'e72bbd4d429ac914a8a6c5bd49632ff6b00d4fef42afb443f0b8047df06c85d2',id,4102444800 FROM ir_users WHERE alias='reg_fixture_6';
