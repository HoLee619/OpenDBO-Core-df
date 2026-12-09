-- 7 day login attendance rewards: one row per account
CREATE TABLE IF NOT EXISTS `attendance` (
  `account_id` int(15) unsigned NOT NULL,
  `streak_days` tinyint(3) unsigned NOT NULL DEFAULT '0',
  `last_claim_date` date DEFAULT NULL,
  PRIMARY KEY (`account_id`)
) ENGINE=InnoDB DEFAULT CHARSET=latin1;
