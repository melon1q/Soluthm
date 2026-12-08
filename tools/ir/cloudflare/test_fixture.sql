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
