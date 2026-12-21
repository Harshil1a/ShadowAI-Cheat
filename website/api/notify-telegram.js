const https = require('https');

function escapeHtml(str) {
    return String(str || '')
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;');
}

function sendTelegramMessage(botToken, payload) {
    return new Promise((resolve, reject) => {
        const body = JSON.stringify(payload);
        const url = new URL(`https://api.telegram.org/bot${botToken}/sendMessage`);
        const req = https.request(
            url,
            {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                    'Content-Length': Buffer.byteLength(body)
                }
            },
            (res) => {
                let data = '';
                res.on('data', (chunk) => (data += chunk));
                res.on('end', () => {
                    try {
                        resolve({ status: res.statusCode, data: JSON.parse(data || '{}') });
                    } catch (e) {
                        resolve({ status: res.statusCode, raw: data });
                    }
                });
            }
        );
        req.on('error', reject);
        req.write(body);
        req.end();
    });
}

module.exports = async (req, res) => {
    res.setHeader('Access-Control-Allow-Origin', '*');
    res.setHeader('Access-Control-Allow-Methods', 'POST, OPTIONS');
    res.setHeader('Access-Control-Allow-Headers', 'Content-Type');

    if (req.method === 'OPTIONS') {
        return res.status(200).end();
    }

    if (req.method !== 'POST') {
        return res.status(405).json({ ok: false, error: 'Method not allowed' });
    }

    const botToken = (process.env.TELEGRAM_BOT_TOKEN || '').trim();
    const chatId = (process.env.TELEGRAM_CHAT_ID || '6602106376').trim();

    if (!botToken) {
        return res.status(500).json({
            ok: false,
            error: 'TELEGRAM_BOT_TOKEN is not configured in server environment variables'
        });
    }

    try {
        const body = typeof req.body === 'string' ? JSON.parse(req.body || '{}') : (req.body || {});
        const orderCode = String(body.orderCode || '').trim();
        const methodLabel = String(body.methodLabel || '').trim();
        const amountText = String(body.amountText || '').trim();
        const email = String(body.email || '').trim();
        const refLabel = String(body.refLabel || 'Reference').trim();
        const utr = String(body.utr || '').trim();
        const actionText = String(body.actionText || 'Check Admin Panel!').trim();

        if (!orderCode || !email || !utr) {
            return res.status(400).json({ ok: false, error: 'Missing required order fields' });
        }

        const timestamp = new Date().toLocaleString('en-IN', { timeZone: 'Asia/Kolkata' });
        const text =
            `🔔 <b>NEW SHADOWAI PAYMENT SUBMITTED!</b>\n` +
            `━━━━━━━━━━━━━━━━━━━━\n` +
            `📦 <b>Order Code:</b> <code>${escapeHtml(orderCode)}</code>\n` +
            `💳 <b>Method:</b> ${escapeHtml(methodLabel)}\n` +
            `💰 <b>Amount:</b> ${escapeHtml(amountText)}\n` +
            `👤 <b>Customer:</b> <code>${escapeHtml(email)}</code>\n` +
            `🧾 <b>${escapeHtml(refLabel)}:</b> <code>${escapeHtml(utr)}</code>\n` +
            `⏰ <b>Timestamp:</b> ${escapeHtml(timestamp)}\n` +
            `━━━━━━━━━━━━━━━━━━━━\n` +
            `👉 <b>Action:</b> ${escapeHtml(actionText)}`;

        const tgRes = await sendTelegramMessage(botToken, {
            chat_id: chatId,
            text,
            parse_mode: 'HTML'
        });

        if (tgRes.status >= 200 && tgRes.status < 300 && tgRes.data && tgRes.data.ok) {
            return res.status(200).json({ ok: true });
        }

        return res.status(502).json({
            ok: false,
            error: (tgRes.data && tgRes.data.description) || 'Telegram API rejected message'
        });
    } catch (err) {
        console.error('[TelegramNotify] Error:', err);
        return res.status(500).json({ ok: false, error: 'Internal server error' });
    }
};
