USE orbitlab;

-- ============================================
-- 1. Satellites
-- ============================================

CREATE TABLE IF NOT EXISTS satellites (
    norad_id BIGINT NOT NULL,
    name VARCHAR(150) NOT NULL,
    international_designator VARCHAR(32),
    created_at DATETIME(6) NOT NULL,

    PRIMARY KEY (norad_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;


-- ============================================
-- 2. Orbital Elements
-- ============================================

CREATE TABLE IF NOT EXISTS orbital_elements (
    id BIGINT NOT NULL AUTO_INCREMENT,
    norad_id BIGINT NOT NULL,

    orbit_format ENUM('TLE', 'OMM') NOT NULL,

    epoch_utc DATETIME(6) NOT NULL,

    inclination_deg DOUBLE NOT NULL,
    eccentricity DOUBLE NOT NULL,
    raan_deg DOUBLE NOT NULL,
    argument_of_perigee_deg DOUBLE NOT NULL,
    mean_anomaly_deg DOUBLE NOT NULL,
    mean_motion_rev_per_day DOUBLE NOT NULL,
    bstar DOUBLE,

    source_name VARCHAR(255),
    raw_data LONGTEXT NOT NULL,

    created_at DATETIME(6) NOT NULL,

    PRIMARY KEY (id),

    CONSTRAINT fk_orbit_satellite
        FOREIGN KEY (norad_id)
        REFERENCES satellites(norad_id),

    INDEX idx_orbit_satellite_epoch (
        norad_id,
        epoch_utc
    )
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;


-- ============================================
-- 3. Astronomical Targets
-- ============================================

CREATE TABLE IF NOT EXISTS astronomical_targets (
    target_id VARCHAR(64) NOT NULL,
    name VARCHAR(150) NOT NULL,
    target_type VARCHAR(64),

    right_ascension_deg DOUBLE NOT NULL,
    declination_deg DOUBLE NOT NULL,
    apparent_magnitude DOUBLE,

    created_at DATETIME(6) NOT NULL,

    PRIMARY KEY (target_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;


-- ============================================
-- 4. Observation Stations
-- ============================================

CREATE TABLE IF NOT EXISTS observation_stations (
    id BIGINT NOT NULL AUTO_INCREMENT,
    name VARCHAR(150) NOT NULL,

    latitude_deg DOUBLE NOT NULL,
    longitude_deg DOUBLE NOT NULL,
    altitude_km DOUBLE NOT NULL,

    created_at DATETIME(6) NOT NULL,

    PRIMARY KEY (id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;


-- ============================================
-- 5. Analysis Jobs
-- ============================================

CREATE TABLE IF NOT EXISTS analysis_jobs (
    id VARCHAR(36) NOT NULL,

    analysis_type ENUM(
        'ORBIT_PROPAGATION',
        'SATELLITE_OBSERVATION',
        'COLLISION_ANALYSIS',
        'ASTRONOMY_INTERFERENCE'
    ) NOT NULL,

    status ENUM(
        'PENDING',
        'RUNNING',
        'COMPLETED',
        'FAILED',
        'CANCELLED'
    ) NOT NULL,

    request_json JSON NOT NULL,

    error_message TEXT,

    created_at DATETIME(6) NOT NULL,
    started_at DATETIME(6),
    completed_at DATETIME(6),

    PRIMARY KEY (id),

    INDEX idx_job_status (status),
    INDEX idx_job_type (analysis_type),
    INDEX idx_job_created (created_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;


-- ============================================
-- 6. Analysis Results
-- ============================================

CREATE TABLE IF NOT EXISTS analysis_results (
    id BIGINT NOT NULL AUTO_INCREMENT,
    job_id VARCHAR(36) NOT NULL,

    schema_version VARCHAR(32) NOT NULL,

    result_json JSON NOT NULL,

    execution_time_ms DOUBLE,

    created_at DATETIME(6) NOT NULL,

    PRIMARY KEY (id),

    CONSTRAINT uq_result_job
        UNIQUE (job_id),

    CONSTRAINT fk_result_job
        FOREIGN KEY (job_id)
        REFERENCES analysis_jobs(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;