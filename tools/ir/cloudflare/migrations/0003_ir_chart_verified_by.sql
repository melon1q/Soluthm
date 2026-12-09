-- Which outside service confirmed the note count of an automatically registered chart (null for operator rows).
-- ir_charts.source keeps its two values: 'operator', or 'bms-ir' for anything the server registered itself.
ALTER TABLE ir_charts ADD COLUMN verified_by TEXT CHECK(verified_by IN ('bms-ir','bms-search'));
UPDATE ir_charts SET verified_by = 'bms-ir' WHERE source = 'bms-ir';
