const NUMBER_FORMAT =
    new Intl.NumberFormat("ko-KR");


// ============================================
// Error Formatting
// ============================================

export function formatError(error) {

    let message =
        error?.message
        ?? "요청을 처리하지 못했습니다.";

    if (Array.isArray(error?.errors)) {

        const fields = error.errors

            .map(item => item.field)

            .filter(Boolean);

        if (fields.length > 0) {

            message +=
                ` (입력값 확인: ${fields.join(", ")})`;

        }

    }

    if (error?.requestId) {

        message +=
            ` (요청 ID: ${error.requestId})`;

    }

    return message;

}


// ============================================
// Table Helpers
// ============================================

export function createCell(value) {

    const cell =
        document.createElement("td");

    cell.textContent =
        value == null || value === ""
            ? "--"
            : String(value);

    return cell;

}


export function createRow(values) {

    const row =
        document.createElement("tr");

    values.forEach(value => {

        row.appendChild(createCell(value));

    });

    return row;

}


export function formatUtc(value) {

    if (!value) {

        return "--";

    }

    return String(value)
        .replace("T", " ")
        .replace(/Z$/, "");

}


export function formatNumber(value, digits = 4) {

    return Number.isFinite(value)

        ? value.toFixed(digits)

        : "--";

}


// ============================================
// Management View
// ============================================

export class ManagementView {

    constructor(columnCount) {

        this.columnCount = columnCount;

        this.tableBody =
            document.getElementById("data-table-body");

        this.recordCount =
            document.getElementById("record-count");

        this.pageInfo =
            document.getElementById("page-info");

        this.previousButton =
            document.getElementById("previous-page");

        this.nextButton =
            document.getElementById("next-page");

        this.listError =
            document.getElementById("list-error");

        this.registrationMessage =
            document.getElementById("registration-message");

        this.registerButton =
            document.getElementById("register-button");

    }


    // ========================================
    // Table Message
    // ========================================

    renderTableMessage(message) {

        const row =
            document.createElement("tr");

        const cell = createCell(message);

        cell.colSpan = this.columnCount;

        cell.className = "table-empty";

        row.appendChild(cell);

        this.tableBody.replaceChildren(row);

    }


    // ========================================
    // Loading State
    // ========================================

    setLoading(loading) {

        this.tableBody.setAttribute(

            "aria-busy",

            String(loading)

        );

        if (loading) {

            this.previousButton.disabled = true;

            this.nextButton.disabled = true;

            this.recordCount.textContent = "--";

            this.pageInfo.textContent = "--";

            this.listError.hidden = true;

            this.renderTableMessage(
                "데이터를 불러오는 중입니다."
            );

        }

    }


    // ========================================
    // Render Page
    // ========================================

    renderPage(page, renderRow) {

        this.tableBody.replaceChildren();

        if (page.content.length === 0) {

            this.renderTableMessage(
                "조회된 데이터가 없습니다."
            );

        } else {

            const fragment =
                document.createDocumentFragment();

            page.content.forEach(record => {

                fragment.appendChild(

                    renderRow(record)

                );

            });

            this.tableBody.appendChild(fragment);

        }

        this.recordCount.textContent =

            `총 ${NUMBER_FORMAT.format(page.totalElements)}개`;

        this.pageInfo.textContent =

            page.totalPages === 0

                ? "0 / 0"

                : `${page.page + 1} / ${page.totalPages}`;

        this.previousButton.disabled =
            page.page <= 0;

        this.nextButton.disabled =
            page.page + 1 >= page.totalPages;

        this.listError.hidden = true;

    }


    // ========================================
    // List Error
    // ========================================

    renderListError(error) {

        this.listError.textContent =
            formatError(error);

        this.listError.hidden = false;

        this.recordCount.textContent = "--";

        this.pageInfo.textContent = "--";

        this.previousButton.disabled = true;

        this.nextButton.disabled = true;

        this.renderTableMessage(
            "데이터를 조회하지 못했습니다."
        );

    }


    // ========================================
    // Registration State
    // ========================================

    setRegistering(registering) {

        this.registerButton.disabled =
            registering;

    }


    showRegistrationMessage(message, error = false) {

        this.registrationMessage.textContent =
            message;

        this.registrationMessage.classList.toggle(

            "error",

            error

        );

        this.registrationMessage.hidden = false;

    }


    clearRegistrationMessage() {

        this.registrationMessage.hidden = true;

        this.registrationMessage.textContent = "";

    }

}