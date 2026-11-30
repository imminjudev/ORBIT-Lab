package com.orbitlab.backend;

import org.junit.jupiter.api.Test;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.jdbc.core.JdbcTemplate;

import javax.sql.DataSource;

import java.sql.Connection;
import java.sql.SQLException;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest
class DatabaseConnectionTest {

    @Autowired
    private DataSource dataSource;

    @Autowired
    private JdbcTemplate jdbcTemplate;

    // 1. DataSource 검증
    @Test
    void testDataSource() {

        assertNotNull(dataSource);
    }

    // 2. 데이터베이스 연결 검증
    @Test
    void testDatabaseConnection() throws SQLException {

        try (Connection connection =
                     dataSource.getConnection()) {

            assertNotNull(connection);

            assertFalse(connection.isClosed());

            assertTrue(connection.isValid(5));
        }
    }

    // 3. MySQL 제품 확인
    @Test
    void testDatabaseProduct() throws SQLException {

        try (Connection connection =
                     dataSource.getConnection()) {

            String productName =
                    connection.getMetaData()
                            .getDatabaseProductName();

            assertEquals("MySQL", productName);
        }
    }

    // 4. 데이터베이스 이름 확인
    @Test
    void testDatabaseName() {

        String databaseName =
                jdbcTemplate.queryForObject(
                        "SELECT DATABASE()",
                        String.class
                );

        assertEquals(
                "orbitlab",
                databaseName
        );
    }

    // 5. 데이터베이스 계정 확인
    @Test
    void testDatabaseUser() {

        String username =
                jdbcTemplate.queryForObject(
                        "SELECT CURRENT_USER()",
                        String.class
                );

        assertNotNull(username);

        assertTrue(
                username.startsWith("orbitlab_user@")
        );
    }

    // 6. SQL 실행 확인
    @Test
    void testSQLExecution() {

        Integer result =
                jdbcTemplate.queryForObject(
                        "SELECT 1",
                        Integer.class
                );

        assertEquals(
                Integer.valueOf(1),
                result
        );
    }

    // 7. MySQL 버전 확인
    @Test
    void testDatabaseVersion() {

        String version =
                jdbcTemplate.queryForObject(
                        "SELECT VERSION()",
                        String.class
                );

        assertNotNull(version);

        assertFalse(version.isBlank());

        System.out.println(
                "[MYSQL VERSION] " + version
        );
    }

    // 8. 데이터베이스 시간 확인
    @Test
    void testDatabaseTimestamp() {

        String timestamp =
                jdbcTemplate.queryForObject(
                        "SELECT CAST(CURRENT_TIMESTAMP AS CHAR)",
                        String.class
                );

        assertNotNull(timestamp);

        assertFalse(timestamp.isBlank());

        System.out.println(
                "[DATABASE TIME] " + timestamp
        );
    }

    // 9. 데이터베이스 문자 인코딩 확인
    @Test
    void testDatabaseCharacterSet() {

        String characterSet =
                jdbcTemplate.queryForObject(
                        "SELECT @@character_set_database",
                        String.class
                );

        assertEquals(
                "utf8mb4",
                characterSet
        );
    }

    // 10. 데이터베이스 세션 시간대 확인
    @Test
    void testDatabaseTimeZone() {

        Integer offset =
                jdbcTemplate.queryForObject(
                        """
                        SELECT TIMESTAMPDIFF(
                            SECOND,
                            UTC_TIMESTAMP(),
                            CURRENT_TIMESTAMP()
                        )
                        """,
                        Integer.class
                );

        assertEquals(
                Integer.valueOf(0),
                offset
        );
    }
}